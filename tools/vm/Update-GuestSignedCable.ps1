#requires -Version 5.1
<#
.SYNOPSIS
Inspect/update/verify/roll back the signed 2024 cable package INSIDE VMware only.
.DESCRIPTION
This script refuses a non-VMware computer or a different computer name before
creating files. The host orchestrator owns VM snapshot, transfers and reboots.
No automatic reboot, boot-policy change, certificate import or default-device
change is performed. Inspect is the default; an already matching package is
never reinstalled. Use Windows PowerShell elevated for mutating phases.
#>
[CmdletBinding()]
param(
    [ValidateSet('Inspect', 'Update', 'Verify', 'Rollback')][string]$Phase = 'Inspect',
    [Parameter(Mandatory = $true)][ValidateNotNullOrEmpty()][string]$ExpectedComputerName,
    [string]$PackageDirectory = '',
    [string]$WorkDirectory = 'C:\NLMatrix\SignedCableUpdate',
    [string]$DevConPath = '',
    [string]$SnapshotName = '',
    [string]$ManifestPath = ''
)

$ErrorActionPreference = 'Stop'
$expectedVersion = '3.3.1.7'
$expectedHardwareId = 'VBAudioVACWDM'
$expectedSysHash = 'f01344602472f1b527de5ee98f18987c03db48fea444e457d061e937f1d531d5'
$sourcePins = [ordered]@{
    'vbMmeCable64_win10.inf' = '61c857be74831cc299d9be62f8d49d137f14063454fc54f859d5bc9b4b813daf'
    'vbaudio_cable64_win10.sys' = $expectedSysHash
    'vbaudio_cable64_win10.cat' = '0a921ebadbe39cf3fa7c14ff37d1ca22565a9651244bd3ac177dc810bc99072e'
}
$script:commands = New-Object 'System.Collections.Generic.List[object]'
$script:beforeBcd = $null
$script:mutationStarted = $false
$script:result = $null
$script:errorText = $null

# The guard precedes all directory creation, driver commands and boot queries.
$computer = Get-CimInstance Win32_ComputerSystem
if ($env:COMPUTERNAME -ne $ExpectedComputerName -or $computer.Manufacturer -notmatch '^VMware') {
    throw 'Guest-only guard refused this machine: expected exact computer name and VMware manufacturer'
}
$os = Get-CimInstance Win32_OperatingSystem
if ([int]$os.BuildNumber -lt 17763 -or $env:PROCESSOR_ARCHITECTURE -ne 'AMD64') {
    throw 'This package workflow requires Windows 10 build 17763+ AMD64'
}
$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = New-Object Security.Principal.WindowsPrincipal($identity)
$isAdministrator = $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
if ($Phase -in @('Update', 'Rollback') -and (!$isAdministrator -or !$SnapshotName)) {
    throw 'Update/Rollback requires an elevated guest process and the snapshot name supplied by the host orchestrator'
}
$WorkDirectory = [IO.Path]::GetFullPath($WorkDirectory)
if (!$ManifestPath) { $ManifestPath = Join-Path $WorkDirectory 'state.json' }
$ManifestPath = [IO.Path]::GetFullPath($ManifestPath)
[void](New-Item -ItemType Directory -Path $WorkDirectory -Force)
$runId = (Get-Date -Format 'yyyyMMdd-HHmmss-fff') + '-' + [guid]::NewGuid().ToString('N').Substring(0, 8)
$runDirectory = Join-Path $WorkDirectory $runId
[void](New-Item -ItemType Directory -Path $runDirectory)
$pnputilPath = Join-Path $env:windir 'System32\pnputil.exe'
$bcdeditPath = Join-Path $env:windir 'System32\bcdedit.exe'

function Write-JsonFile([string]$Path, $Value) {
    $temporary = $Path + '.tmp-' + [guid]::NewGuid().ToString('N')
    [IO.File]::WriteAllText($temporary, ($Value | ConvertTo-Json -Depth 25), (New-Object Text.UTF8Encoding($false)))
    if (Test-Path -LiteralPath $Path) { [IO.File]::Replace($temporary, $Path, $null) }
    else { [IO.File]::Move($temporary, $Path) }
}

function Invoke-Recorded([string]$Name, [string]$Executable, [string[]]$Arguments, [int[]]$AcceptedCodes = @(0)) {
    $logPath = Join-Path $runDirectory ($Name + '.log')
    $output = @(& $Executable @Arguments 2>&1)
    $code = $LASTEXITCODE
    $output | Out-File -LiteralPath $logPath -Encoding utf8
    $command = [pscustomobject]@{ name = $Name; executable = $Executable; arguments = $Arguments; exitCode = $code; log = $logPath }
    $script:commands.Add($command)
    if ($code -notin $AcceptedCodes) { throw "$Name failed with exit $code; see $logPath" }
    return $command
}

function Resolve-ServiceImage([string]$Path) {
    if (!$Path) { return '' }
    $resolved = [Environment]::ExpandEnvironmentVariables($Path.Trim('"'))
    if ($resolved.StartsWith('\??\')) { $resolved = $resolved.Substring(4) }
    if ($resolved.StartsWith('\SystemRoot\', [StringComparison]::OrdinalIgnoreCase)) {
        $resolved = Join-Path $env:windir $resolved.Substring(12)
    }
    return $resolved
}

function Get-CableState {
    $nodes = @()
    foreach ($node in @(Get-PnpDevice -Class MEDIA -PresentOnly -ErrorAction SilentlyContinue)) {
        $ids = @((Get-PnpDeviceProperty -InstanceId $node.InstanceId -KeyName 'DEVPKEY_Device_HardwareIds' -ErrorAction SilentlyContinue).Data)
        if ($expectedHardwareId -notin $ids) { continue }
        $problemProperty = Get-PnpDeviceProperty -InstanceId $node.InstanceId -KeyName 'DEVPKEY_Device_ProblemCode' -ErrorAction SilentlyContinue
        $problemCode = if ($problemProperty) { [int]$problemProperty.Data } else { -1 }
        $nodes += [pscustomobject]@{ instanceId = $node.InstanceId; friendlyName = $node.FriendlyName; status = [string]$node.Status; problemCode = $problemCode; hardwareIds = $ids }
    }
    $signedDrivers = @(Get-CimInstance Win32_PnPSignedDriver | Where-Object { $_.DeviceID -in @($nodes | ForEach-Object { $_.instanceId }) })
    $bindings = @($signedDrivers | ForEach-Object {
        [pscustomobject]@{ instanceId = $_.DeviceID; version = $_.DriverVersion; driverDate = [string]$_.DriverDate; publishedInf = $_.InfName; provider = $_.DriverProviderName; cimIsSigned = $_.IsSigned }
    })
    $service = Get-CimInstance Win32_SystemDriver -Filter "Name='VBAudioVACMME'" -ErrorAction SilentlyContinue
    $imagePath = if ($service) { Resolve-ServiceImage $service.PathName } else { '' }
    $image = $null
    if ($imagePath -and (Test-Path -LiteralPath $imagePath)) {
        $signature = Get-AuthenticodeSignature -LiteralPath $imagePath
        $file = Get-Item -LiteralPath $imagePath
        $image = [pscustomobject]@{ path = $imagePath; bytes = $file.Length; sha256 = (Get-FileHash -LiteralPath $imagePath -Algorithm SHA256).Hash.ToLowerInvariant(); signature = [string]$signature.Status; signer = $signature.SignerCertificate.Subject }
    }
    $matching = $nodes.Count -eq 1 -and $bindings.Count -eq 1 -and $bindings[0].version -eq $expectedVersion `
        -and $nodes[0].problemCode -eq 0 -and $image -and $image.sha256 -eq $expectedSysHash `
        -and $image.signature -eq 'Valid' -and $service.State -eq 'Running'
    return [pscustomobject]@{ nodes = $nodes; bindings = $bindings; serviceState = $(if ($service) { $service.State } else { 'Absent' }); image = $image; targetMatches = [bool]$matching; bootTime = $os.LastBootUpTime.ToUniversalTime().ToString('o') }
}

function Get-BcdSnapshot([string]$Name) {
    $current = @(& $bcdeditPath /enum '{current}' /v 2>&1)
    $currentCode = $LASTEXITCODE
    $all = @(& $bcdeditPath /enum all /v 2>&1)
    $allCode = $LASTEXITCODE
    $currentText = ($current | ForEach-Object { [string]$_ }) -join "`r`n"
    $allText = ($all | ForEach-Object { [string]$_ }) -join "`r`n"
    [IO.File]::WriteAllText((Join-Path $runDirectory ($Name + '.current.txt')), $currentText)
    [IO.File]::WriteAllText((Join-Path $runDirectory ($Name + '.all.txt')), $allText)
    $testSigningEnabled = $currentText -match '(?im)^\s*testsigning\s+(Yes|On|True|1|Si|Sì)\s*$'
    $integrityDisabled = $currentText -match '(?im)^\s*nointegritychecks\s+(Yes|On|True|1|Si|Sì)\s*$'
    return [pscustomobject]@{ currentExitCode = $currentCode; allExitCode = $allCode; current = $currentText; all = $allText; testSigningEnabled = $testSigningEnabled; noIntegrityChecksEnabled = $integrityDisabled; normalSigning = ($currentCode -eq 0 -and !$testSigningEnabled -and !$integrityDisabled) }
}

function Get-ValidatedSource {
    if (!$PackageDirectory) { throw 'PackageDirectory is required unless the target is already installed' }
    $sourceRoot = (Resolve-Path -LiteralPath $PackageDirectory).Path
    $files = @()
    foreach ($name in $sourcePins.Keys) {
        $path = Join-Path $sourceRoot $name
        if (!(Test-Path -LiteralPath $path)) { throw "Source file missing: $path; disk ID 222 is not a subdirectory" }
        $hash = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant()
        if ($hash -ne $sourcePins[$name]) { throw "Source hash mismatch: $name" }
        $signature = if ([IO.Path]::GetExtension($name) -in @('.sys', '.cat')) { Get-AuthenticodeSignature -LiteralPath $path } else { $null }
        if ($signature -and $signature.Status -ne 'Valid') { throw "Source signature verification failed: $name ($($signature.Status))" }
        $files += [pscustomobject]@{ name = $name; path = $path; sha256 = $hash; signature = $(if ($signature) { [string]$signature.Status } else { 'CatalogMember' }); signer = $(if ($signature) { $signature.SignerCertificate.Subject } else { $null }) }
    }
    return [pscustomobject]@{ directory = $sourceRoot; inf = (Join-Path $sourceRoot 'vbMmeCable64_win10.inf'); files = $files }
}

function Export-InstalledPackages($State) {
    $backupRoot = Join-Path $runDirectory 'original-packages'
    [void](New-Item -ItemType Directory -Path $backupRoot)
    $backups = @()
    foreach ($binding in @($State.bindings)) {
        if ($binding.publishedInf -notmatch '^oem[0-9]+\.inf$') { throw 'Installed package has no unambiguous OEM INF to export' }
        $destination = Join-Path $backupRoot $binding.publishedInf
        [void](New-Item -ItemType Directory -Path $destination)
        $null = Invoke-Recorded ('export-' + $binding.publishedInf) $pnputilPath @('/export-driver', $binding.publishedInf, $destination)
        $inventory = @(Get-ChildItem -LiteralPath $destination -File -Recurse | ForEach-Object {
            [pscustomobject]@{ path = $_.FullName; sha256 = (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant() }
        })
        $infs = @(Get-ChildItem -LiteralPath $destination -File -Recurse -Filter '*.inf')
        if ($infs.Count -ne 1 -or $inventory.Count -lt 2) { throw 'Exported package inventory is incomplete or ambiguous' }
        $backups += [pscustomobject]@{ originalBinding = $binding; directory = $destination; inf = $infs[0].FullName; files = $inventory }
    }
    return $backups
}

function Assert-DevCon {
    if (!$DevConPath -or !(Test-Path -LiteralPath $DevConPath)) { throw 'The exact-device fallback requires DevConPath supplied by the host orchestrator' }
    $hash = (Get-FileHash -LiteralPath $DevConPath -Algorithm SHA256).Hash.ToLowerInvariant()
    if ($hash -ne '282ff232c35fcb82dad2fdae56c775523409494b175a5a83d7441b5fa65cb3f9') {
        throw 'DevCon is not the hash-pinned SDK helper shipped in driver/package'
    }
}

try {
    $before = Get-CableState
    Write-JsonFile (Join-Path $runDirectory 'before.json') $before
    $script:beforeBcd = Get-BcdSnapshot 'before-bcd'
    if ($Phase -in @('Update', 'Rollback') -and ($script:beforeBcd.currentExitCode -ne 0 -or $script:beforeBcd.allExitCode -ne 0)) {
        throw 'Cannot record BCD before mutation'
    }
    if ($Phase -eq 'Inspect') {
        $source = if ($PackageDirectory) { Get-ValidatedSource } else { $null }
        $script:result = [ordered]@{ status = $(if ($before.targetMatches) { 'ALREADY_TARGET' } else { 'INSPECTED' }); changed = $false; before = $before; source = $source; normalSigning = $script:beforeBcd.normalSigning }
    }
    elseif ($Phase -eq 'Verify') {
        $manifest = if (Test-Path -LiteralPath $ManifestPath) { Get-Content -LiteralPath $ManifestPath -Raw | ConvertFrom-Json } else { $null }
        $rebootObserved = !$manifest -or $before.bootTime -ne $manifest.bootTimeBeforeUpdate
        $script:result = [ordered]@{ status = $(if ($before.targetMatches -and $rebootObserved) { 'TARGET_VERIFIED' } elseif ($before.targetMatches) { 'REBOOT_NOT_YET_OBSERVED' } else { 'TARGET_NOT_BOUND' }); changed = $false; state = $before; rebootObserved = $rebootObserved; normalSigning = $script:beforeBcd.normalSigning }
        if (!$before.targetMatches) { throw 'Target package is not bound/running with expected PnP version, image hash and problem code 0' }
    }
    elseif ($Phase -eq 'Update' -and $before.targetMatches) {
        $script:result = [ordered]@{ status = 'ALREADY_TARGET'; changed = $false; before = $before; normalSigning = $script:beforeBcd.normalSigning; rebootRequired = $false }
    }
    elseif ($Phase -eq 'Update') {
        if ($before.nodes.Count -ne 1 -or $before.bindings.Count -ne 1) { throw 'Update requires exactly one existing cable node; absent/duplicate devices need a separate deliberate guest install/cleanup' }
        $source = Get-ValidatedSource
        $backups = @(Export-InstalledPackages $before)
        $null = Invoke-Recorded 'export-bcd' $bcdeditPath @('/export', (Join-Path $runDirectory 'original.bcd'))
        $manifest = [ordered]@{ computerName = $env:COMPUTERNAME; snapshotName = $SnapshotName; bootTimeBeforeUpdate = $before.bootTime; before = $before; source = $source; backups = $backups; bcdBefore = $script:beforeBcd; updatedAt = [DateTimeOffset]::Now.ToString('o'); state = 'BACKED_UP' }
        Write-JsonFile $ManifestPath $manifest
        $script:mutationStarted = $true
        $null = Invoke-Recorded 'pnputil-add-install' $pnputilPath @('/add-driver', $source.inf, '/install') @(0, 3010, 1641)
        $afterPnP = Get-CableState
        Write-JsonFile (Join-Path $runDirectory 'after-pnputil.json') $afterPnP
        $bindingSelected = $afterPnP.bindings.Count -eq 1 -and $afterPnP.bindings[0].version -eq $expectedVersion
        if (!$bindingSelected) {
            Assert-DevCon
            $null = Invoke-Recorded 'devcon-exact-hardware-id' $DevConPath @('update', $source.inf, $expectedHardwareId) @(0, 1)
        }
        $after = Get-CableState
        $manifest.state = 'REBOOT_REQUIRED'
        $manifest['after'] = $after
        Write-JsonFile $ManifestPath $manifest
        $script:result = [ordered]@{ status = 'REBOOT_REQUIRED'; changed = $true; rebootRequired = $true; snapshotName = $SnapshotName; manifest = $ManifestPath; before = $before; after = $after; normalSigning = $script:beforeBcd.normalSigning }
    }
    else {
        if (!(Test-Path -LiteralPath $ManifestPath)) { throw 'Rollback requires the state manifest written before Update' }
        $manifest = Get-Content -LiteralPath $ManifestPath -Raw | ConvertFrom-Json
        if ($manifest.computerName -ne $env:COMPUTERNAME -or @($manifest.backups).Count -ne 1 -or $before.nodes.Count -ne 1) { throw 'Rollback manifest or existing device inventory is ambiguous' }
        foreach ($file in @($manifest.backups[0].files)) {
            if (!(Test-Path -LiteralPath $file.path) -or (Get-FileHash -LiteralPath $file.path -Algorithm SHA256).Hash.ToLowerInvariant() -ne $file.sha256) { throw 'Rollback package hash verification failed' }
        }
        Assert-DevCon
        $script:mutationStarted = $true
        $null = Invoke-Recorded 'rollback-stage' $pnputilPath @('/add-driver', $manifest.backups[0].inf) @(0, 3010)
        $null = Invoke-Recorded 'rollback-exact-hardware-id' $DevConPath @('update', $manifest.backups[0].inf, $expectedHardwareId) @(0, 1)
        $script:result = [ordered]@{ status = 'ROLLBACK_REBOOT_REQUIRED'; changed = $true; rebootRequired = $true; snapshotName = $SnapshotName; manifest = $ManifestPath; after = (Get-CableState) }
    }
}
catch {
    $script:errorText = $_.Exception.Message
}
finally {
    $afterBcd = $null
    try { $afterBcd = Get-BcdSnapshot 'after-bcd' } catch { if (!$script:errorText) { $script:errorText = 'Post-operation BCD read failed: ' + $_.Exception.Message } }
    $bcdPreserved = $script:beforeBcd -and $afterBcd -and $script:beforeBcd.currentExitCode -eq 0 -and $afterBcd.currentExitCode -eq 0 `
        -and $script:beforeBcd.current -ceq $afterBcd.current -and $script:beforeBcd.all -ceq $afterBcd.all
    if ($script:mutationStarted -and !$bcdPreserved -and !$script:errorText) { $script:errorText = 'BCD text changed during operation; no further changes or reboot attempted' }
    $summary = [ordered]@{
        phase = $Phase; computerName = $env:COMPUTERNAME; manufacturer = $computer.Manufacturer; osBuild = $os.BuildNumber
        pass = !$script:errorText; error = $script:errorText; result = $script:result
        mutationStarted = $script:mutationStarted; bcdPreserved = [bool]$bcdPreserved; bootPolicyChangedByScript = $false
        rebootExecuted = $false; hostDriverTouched = $false; commands = @($script:commands.ToArray()); artifacts = $runDirectory
    }
    Write-JsonFile (Join-Path $runDirectory 'summary.json') $summary
    Write-JsonFile (Join-Path $WorkDirectory 'latest-summary.json') $summary
    $summary | ConvertTo-Json -Depth 25
}
if ($script:errorText) { exit 1 }
exit 0
