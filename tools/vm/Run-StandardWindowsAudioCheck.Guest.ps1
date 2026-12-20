#requires -Version 5.1
<# Guest worker. Installs nothing and never changes BCD or audio defaults. #>
[CmdletBinding()]
param([Parameter(Mandatory)][string]$SpecPath)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$spec = Get-Content -LiteralPath $SpecPath -Raw | ConvertFrom-Json
$lab = Split-Path -Parent $SpecPath
$evidence = Join-Path $lab 'evidence'
New-Item -ItemType Directory -Path $evidence -Force | Out-Null
$checks = New-Object 'System.Collections.Generic.List[object]'
$failure = $null
$utf8 = New-Object Text.UTF8Encoding($false)
$bcdBefore = ''
$started = [DateTimeOffset]::Now.ToString('o')
function Save-Json([string]$Path, $Value) {
    [IO.File]::WriteAllText($Path, ($Value | ConvertTo-Json -Depth 50), $utf8)
}
function Record([string]$Name, [bool]$Pass, $Details) {
    $checks.Add([ordered]@{ name = $Name; pass = $Pass; details = $Details })
}
function Run-Child([string]$Name, [string]$Exe, [string[]]$Arguments, [int]$TimeoutSeconds = 30) {
    $quoted = @($Arguments | ForEach-Object { '"' + $_ + '"' })
    $out = Join-Path $evidence ($Name + '.stdout.log')
    $err = Join-Path $evidence ($Name + '.stderr.log')
    $timer = [Diagnostics.Stopwatch]::StartNew()
    $child = Start-Process -FilePath $Exe -ArgumentList $quoted -WindowStyle Hidden -PassThru -RedirectStandardOutput $out -RedirectStandardError $err
    # Keep the process handle before the fast child can exit. Windows
    # PowerShell 5.1 otherwise may lose ExitCode after Refresh().
    $null = $child.Handle
    $timeout = $false
    try {
        if (-not $child.WaitForExit($TimeoutSeconds * 1000)) {
            $timeout = $true
            # Only this owned child tree: a timed-out route script may own a
            # router, whose finally block cannot run after forced termination.
            & taskkill.exe /PID $child.Id /T /F 2>&1 | Out-Null
            if (-not $child.WaitForExit(5000)) { throw "Owned child $Name did not stop" }
        }
        $code = $child.ExitCode
    } finally { $timer.Stop(); $child.Dispose() }
    return [pscustomobject]@{ exitCode = $code; timedOut = $timeout; elapsedSeconds = $timer.Elapsed.TotalSeconds; stdout = $out; stderr = $err }
}
try {
    $manifest = Get-Content -LiteralPath (Join-Path $lab 'payload-manifest.json') -Raw | ConvertFrom-Json
    $hashChecks = @()
    foreach ($entry in $manifest.files) {
        if ([IO.Path]::GetFileName($entry.name) -ne $entry.name) { throw 'Manifest entry must be one filename' }
        $actual = (Get-FileHash -LiteralPath (Join-Path $lab $entry.name) -Algorithm SHA256).Hash
        $hashChecks += [ordered]@{ name = $entry.name; expected = $entry.sha256; actual = $actual; pass = $actual -eq $entry.sha256 }
    }
    Save-Json (Join-Path $evidence 'payload-hashes.json') $hashChecks
    $hashOk = @($hashChecks | Where-Object { -not $_.pass }).Count -eq 0
    Record 'deployed-payload-hashes' $hashOk @{ count = $hashChecks.Count }
    if (-not $hashOk) { throw 'Guest payload hashes differ from host build' }

    $bcdBefore = (& bcdedit.exe /enum '{current}' 2>&1 | Out-String)
    $bcdCode = $LASTEXITCODE
    [IO.File]::WriteAllText((Join-Path $evidence 'bcd-before.txt'), $bcdBefore, $utf8)
    $normalSigning = $bcdCode -eq 0 -and $bcdBefore.Length -gt 20 -and $bcdBefore -notmatch '(?im)^\s*(testsigning|nointegritychecks)\s+(Yes|On|True|1|Sì)\s*$'
    Record 'normal-windows-signing-mode' $normalSigning @{ bcdExit = $bcdCode; testsigningEnabled = -not $normalSigning }
    $os = Get-CimInstance Win32_OperatingSystem | Select-Object Caption, Version, BuildNumber, OSArchitecture
    $audioDrivers = @(Get-CimInstance Win32_PnPSignedDriver | Where-Object { $_.DeviceClass -eq 'MEDIA' } |
        Select-Object DeviceName, DeviceID, DriverProviderName, DriverVersion, InfName, IsSigned, Signer)
    $systemDrivers = @(Get-CimInstance Win32_SystemDriver | Where-Object { $_.Name -match 'audio|virtual|cable|matrix' } |
        Select-Object Name, DisplayName, State, StartMode, PathName)
    Save-Json (Join-Path $evidence 'windows-baseline.json') @{ os = $os; powershell = $PSVersionTable.PSVersion.ToString(); audioDrivers = $audioDrivers; services = $systemDrivers }
    $selectedDrivers = @($audioDrivers | Where-Object { $_.DeviceName -like ('*' + $spec.expectedDriverName + '*') })
    $signed = $selectedDrivers.Count -gt 0 -and @($selectedDrivers | Where-Object { -not $_.IsSigned }).Count -eq 0
    Record 'installed-selected-driver-reports-signed' $signed @{ expectedName = $spec.expectedDriverName; matches = $selectedDrivers }
    if (-not $normalSigning -or -not $signed) { throw 'Standard-Windows baseline failed; no audio tests started' }

    $checker = Join-Path $lab 'NLMatrixEndpointCheck.exe'
    $clockRecovery = Run-Child 'clock-recovery' (Join-Path $lab 'NLMatrixRouter.exe') @('--clock-recovery-test') 10
    Record 'graph-recovers-injected-30ms-stall' ($clockRecovery.exitCode -eq 0 -and -not $clockRecovery.timedOut) $clockRecovery
    $probe = Run-Child 'endpoint-inventory' $checker @('--probe')
    Record 'endpoint-probe' ($probe.exitCode -eq 0 -and -not $probe.timedOut) $probe
    $native = Run-Child 'native-pair-strict' $checker @('--verify-pair', '--render', $spec.renderEndpoint, '--capture', $spec.captureEndpoint,
        '--seconds', '8', '--base-frequency', '1000', '--frequency-step', '40', '--settle-ms', '1000') 30
    $nativeMetrics = Get-Content -LiteralPath $native.stdout -Raw | ConvertFrom-Json
    Save-Json (Join-Path $evidence 'native-pair-strict.json') $nativeMetrics
    $nativePass = $native.exitCode -eq 0 -and -not $native.timedOut -and $nativeMetrics.pass -and $nativeMetrics.continuityStrict
    Record 'native-render-to-capture-strict' $nativePass @{ process = $native; metrics = $nativeMetrics }

    # Preserve a native FAIL and still measure NL's independently guarded route.
    # The reused suite checks idle endpoints itself and never uses --allow-active.
    $routeDirectory = Join-Path $evidence 'nl-route'
    $route = Run-Child 'nl-route-suite' 'C:\Windows\System32\WindowsPowerShell\v1.0\powershell.exe' @(
        '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', (Join-Path $lab 'Test-SignedEndpointRoute.ps1'),
        '-RenderEndpoint', $spec.renderEndpoint, '-CaptureEndpoint', $spec.captureEndpoint,
        '-RouterExe', (Join-Path $lab 'NLMatrixRouter.exe'), '-EndpointCheckExe', $checker,
        '-OutDirectory', $routeDirectory, '-SoakSeconds', $spec.soakSeconds.ToString()
    ) 180
    $routeSummaryPath = Join-Path $routeDirectory 'summary.json'
    $routeSummary = if (Test-Path -LiteralPath $routeSummaryPath) { Get-Content -LiteralPath $routeSummaryPath -Raw | ConvertFrom-Json } else { $null }
    $routePass = $route.exitCode -eq 0 -and -not $route.timedOut -and $null -ne $routeSummary -and $routeSummary.pass
    Record 'nl-full-route-48k-44k1-gain-mute-mix-minus-reopen-soak' $routePass @{ process = $route; summary = $routeSummary }

    $uiReport = Join-Path $evidence 'mixer-ui\selftest.json'
    $ui = Run-Child 'mixer-ui-selftest' (Join-Path $lab 'NL Audio Mixer.exe') @('--ui-selftest', $uiReport) 20
    $uiSummary = if (Test-Path -LiteralPath $uiReport) { Get-Content -LiteralPath $uiReport -Raw | ConvertFrom-Json } else { $null }
    Record 'mixer-offline-ui' ($ui.exitCode -eq 0 -and -not $ui.timedOut -and $null -ne $uiSummary -and $uiSummary.verdict -eq 'PASS' -and -not $uiSummary.audioOpened) @{ process = $ui; report = $uiSummary }
    if ($spec.legacyScriptName) {
        $legacyOutput = Join-Path $evidence 'legacy'
        New-Item -ItemType Directory -Path $legacyOutput -Force | Out-Null
        $legacy = Run-Child 'legacy-check' 'C:\Windows\System32\WindowsPowerShell\v1.0\powershell.exe' @(
            '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', (Join-Path $lab $spec.legacyScriptName),
            '-LabDirectory', $lab, '-OutputDirectory', $legacyOutput
        ) 180
        Record 'legacy-coordinated-script' ($legacy.exitCode -eq 0 -and -not $legacy.timedOut) $legacy
    }
} catch {
    $failure = $_.Exception.Message
    Record 'worker-completed' $false @{ error = $failure }
} finally {
    if ($bcdBefore) {
        $bcdAfter = (& bcdedit.exe /enum '{current}' 2>&1 | Out-String)
        [IO.File]::WriteAllText((Join-Path $evidence 'bcd-after.txt'), $bcdAfter, $utf8)
        Record 'bcd-unchanged' ($bcdAfter -ceq $bcdBefore) @{}
    }
    $passed = @($checks | Where-Object { -not $_.pass }).Count -eq 0 -and -not $failure
    Save-Json (Join-Path $evidence 'summary.json') ([ordered]@{
        suite = 'standard-windows-vm-audio'; verdict = $(if ($passed) { 'PASS' } else { 'FAIL' }); pass = $passed
        startedAt = $started; finishedAt = [DateTimeOffset]::Now.ToString('o'); error = $failure
        renderEndpoint = $spec.renderEndpoint; captureEndpoint = $spec.captureEndpoint
        installsPerformed = $false; bcdChangesRequested = $false; audioDefaultsChanged = $false
        legacyRequested = [bool]$spec.legacyScriptName; checks = @($checks.ToArray())
    })
    $artifacts = @(Get-ChildItem -LiteralPath $evidence -File -Recurse | ForEach-Object {
        [ordered]@{ relativePath = $_.FullName.Substring($evidence.Length + 1); sha256 = (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash; bytes = $_.Length }
    })
    Save-Json (Join-Path $evidence 'artifact-manifest.json') @{ files = $artifacts }
    $archive = Join-Path $lab 'evidence.zip'
    Compress-Archive -LiteralPath $evidence -DestinationPath $archive -CompressionLevel Optimal
    Save-Json (Join-Path $lab 'completed.json') @{ archiveSha256 = (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash; verdict = $(if ($passed) { 'PASS' } else { 'FAIL' }); archive = $archive }
}
if ($passed) { exit 0 }
exit 1
