#requires -Version 5.1
<#
.SYNOPSIS
    Verifies NLMatrixUI offline, plus an explicitly selected virtual pair in VMware.
.DESCRIPTION
    Runs only --independent-test in a new evidence directory. The GUI produces a
    real profile, reloads it, rescans devices and runs test tones into a null
    destination. Does not run the legacy --selftest: that path has no supported
    preferences/profile directory isolation and can open the operator's devices.
    If LabDirectory/run-spec.json exists, a VMware-only Quick Connect test sends
    distinct diagnostic tones to that spec's virtual render endpoint and observes
    its paired capture endpoint independently. No spec means offline checks only.
    Installs nothing; changes no BCD, audio defaults or saved user profile.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$LabDirectory,
    [Parameter(Mandatory)][string]$OutputDirectory
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$lab = (Resolve-Path -LiteralPath $LabDirectory).Path
$output = [IO.Path]::GetFullPath($OutputDirectory)
New-Item -ItemType Directory -Path $output -Force | Out-Null
$utf8 = New-Object Text.UTF8Encoding($false)
$checks = New-Object 'System.Collections.Generic.List[object]'
$failure = $null
$audioOpened = $null
$quickConnectExecuted = $false
$started = [DateTimeOffset]::Now.ToString('o')
$uiExe = Join-Path $lab 'NLMatrixUI.exe'
$routerExe = Join-Path $lab 'NLMatrixRouter.exe'
$artifactDirectory = Join-Path $output ('independent-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $artifactDirectory -Force | Out-Null
$stateDirectory = Join-Path $env:APPDATA 'NL Audio Matrix'
$stateFiles = @('preferences.json', 'last_session_profile.json', 'layouts\Last session.json')

function Save-Json([string]$Path, $Value) {
    [IO.File]::WriteAllText($Path, ($Value | ConvertTo-Json -Depth 30), $utf8)
}
function Record([string]$Name, [bool]$Pass, $Details) {
    $checks.Add([ordered]@{ name = $Name; pass = $Pass; details = $Details })
}
function Get-UserState {
    $result = @()
    foreach ($relative in $stateFiles) {
        $path = Join-Path $stateDirectory $relative
        $present = Test-Path -LiteralPath $path -PathType Leaf
        $result += [ordered]@{ relativePath = $relative; present = $present; sha256 = $(if ($present) { (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash } else { $null }) }
    }
    return $result
}
function Run-Owned([string]$Name, [string]$Exe, [string[]]$Arguments, [int]$TimeoutSeconds) {
    $stdout = Join-Path $output ($Name + '.stdout.log')
    $stderr = Join-Path $output ($Name + '.stderr.log')
    $quoted = @($Arguments | ForEach-Object { '"' + $_ + '"' })
    $child = Start-Process -FilePath $Exe -ArgumentList $quoted -WindowStyle Hidden -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr
    # Cache the process handle before it exits. Windows PowerShell 5.1 can
    # otherwise lose ExitCode for Start-Process children after WaitForExit.
    $null = $child.Handle
    $timedOut = $false
    try {
        if (-not $child.WaitForExit($TimeoutSeconds * 1000)) {
            $timedOut = $true
            & taskkill.exe /PID $child.Id /T /F 2>&1 | Out-Null
            if (-not $child.WaitForExit(5000)) { throw "Owned test child did not stop: $Name" }
        }
        return [ordered]@{ exitCode = $child.ExitCode; timedOut = $timedOut; stdout = $stdout; stderr = $stderr }
    } finally { $child.Dispose() }
}

function Run-QuickConnectPair($Spec) {
    $computer = Get-CimInstance Win32_ComputerSystem -ErrorAction Stop
    $inVmware = $computer.Manufacturer -match 'VMware' -and $computer.Model -match 'VMware|Virtual'
    Record 'quick-connect-confined-to-vmware' $inVmware @{ manufacturer = $computer.Manufacturer; model = $computer.Model }
    if (-not $inVmware) { throw 'Real Quick Connect endpoint test is restricted to VMware; no audio was started' }
    if ([string]::IsNullOrWhiteSpace($Spec.renderEndpoint) -or [string]::IsNullOrWhiteSpace($Spec.captureEndpoint)) {
        throw 'run-spec.json must explicitly select renderEndpoint and captureEndpoint'
    }
    if ($Spec.expectedDriverName -notmatch 'VB-Audio|VBMatrix|Virtual|CABLE') {
        throw 'Quick Connect diagnostic needs an explicitly selected virtual driver pair'
    }
    $existingRouter = @(Get-CimInstance Win32_Process -Filter "Name='NLMatrixRouter.exe'" -ErrorAction Stop)
    if ($existingRouter.Count -gt 0) { throw 'An engine is already running; Quick Connect test leaves it alone' }
    $checker = Join-Path $lab 'NLMatrixEndpointCheck.exe'
    if (-not (Test-Path -LiteralPath $checker -PathType Leaf)) { throw 'NLMatrixEndpointCheck.exe missing from LabDirectory' }
    $selected = @{}
    foreach ($entry in @(
        @{ direction = 'render'; selector = [string]$Spec.renderEndpoint },
        @{ direction = 'capture'; selector = [string]$Spec.captureEndpoint }
    )) {
        $probeRun = Run-Owned ('qc-preflight-' + $entry.direction) $checker @('--probe', '--endpoint', $entry.selector) 10
        $probe = Get-Content -LiteralPath $probeRun.stdout -Raw | ConvertFrom-Json
        $found = @($probe.endpoints | Where-Object { $_.direction -eq $entry.direction })
        if ($probeRun.exitCode -ne 0 -or $probeRun.timedOut -or $found.Count -ne 1 `
            -or -not $found[0].sessionsKnown -or $found[0].activeOtherSessions -ne 0 `
            -or $found[0].mixFormat.channels -ne 2 -or -not $found[0].mixFormat.codecSupported `
            -or $found[0].name -notlike ('*' + $Spec.expectedDriverName + '*')) {
            throw ('Quick Connect refused unavailable, active, ambiguous or unexpected virtual endpoint: ' + $entry.direction)
        }
        $selected[$entry.direction] = $found[0]
    }
    $qcDirectory = Join-Path $output ('quick-connect-' + [guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $qcDirectory -Force | Out-Null
    $qcLog = Join-Path $qcDirectory 'quick-connect.log'
    $qcPresets = Join-Path $qcDirectory 'presets'
    $readyFile = Join-Path $env:TEMP 'nlmatrix_qc_ready.txt'
    if (Test-Path -LiteralPath $readyFile) { Remove-Item -LiteralPath $readyFile -Force }
    $arguments = @('--quickconnecttest', '--qc-test-tone', '--qc-independent-clock', '--qc-windows-endpoint',
        '--qc-render-endpoint', $selected.render.name, '--qc-hold', '14', '--qc-log', $qcLog, '--qc-preset-dir', $qcPresets)
    $quoted = @($arguments | ForEach-Object { '"' + $_ + '"' })
    $ownedGui = Start-Process -FilePath $uiExe -ArgumentList $quoted -WindowStyle Hidden -PassThru `
        -RedirectStandardOutput (Join-Path $qcDirectory 'gui.stdout.log') -RedirectStandardError (Join-Path $qcDirectory 'gui.stderr.log')
    $null = $ownedGui.Handle
    $script:quickConnectExecuted = $true
    $script:audioOpened = $true
    try {
        $ready = $false
        $deadline = [DateTime]::UtcNow.AddSeconds(15)
        while (-not $ownedGui.HasExited -and [DateTime]::UtcNow -lt $deadline) {
            if ((Test-Path -LiteralPath $readyFile) -and (Get-Content -LiteralPath $readyFile -Raw) -match 'READY engine=1' `
                -and (Test-Path -LiteralPath $qcLog) -and (Get-Content -LiteralPath $qcLog -Raw) -match 'QC ENGINE RUNNING') {
                $ready = $true
                break
            }
            Start-Sleep -Milliseconds 100
        }
        Record 'quick-connect-engine-started-by-old-gui' $ready @{ log = $qcLog; outputDirectory = $qcDirectory }
        if (-not $ready) { throw 'Old GUI Quick Connect did not report its engine ready' }
        $presets = @(Get-ChildItem -LiteralPath $qcPresets -Filter '*.json' -File)
        if ($presets.Count -ne 1) { throw 'Expected exactly one isolated Quick Connect preset' }
        $preset = Get-Content -LiteralPath $presets[0].FullName -Raw | ConvertFrom-Json
        $safeRoute = $preset.graphClock -eq 'independent' -and [string]::IsNullOrEmpty($preset.asio) `
            -and @($preset.sources).Count -eq 1 -and $preset.sources[0].type -eq 'test' `
            -and @($preset.sources[0].channels).Count -eq 2 -and $preset.sources[0].channels[0] -eq 0 -and $preset.sources[0].channels[1] -eq 1 `
            -and @($preset.destinations).Count -eq 1 -and $preset.destinations[0].type -eq 'render' `
            -and $preset.destinations[0].endpoint -eq $selected.render.name
        Record 'quick-connect-preset-only-explicit-virtual-route' $safeRoute @{ preset = $presets[0].FullName }
        if (-not $safeRoute) { throw 'Quick Connect preset differs from the bounded two-channel virtual scenario' }
        $captureRun = Run-Owned 'qc-independent-capture' $checker @('--observe-capture', '--capture', $selected.capture.id,
            '--seconds', '3', '--settle-ms', '1000', '--expect-level', '0.25', '--base-frequency', '1000', '--frequency-step', '40') 20
        $metrics = Get-Content -LiteralPath $captureRun.stdout -Raw | ConvertFrom-Json
        Save-Json (Join-Path $qcDirectory 'capture-metrics.json') $metrics
        $strict = $captureRun.exitCode -eq 0 -and -not $captureRun.timedOut -and $metrics.pass `
            -and $metrics.captureDiscontinuities -eq 0 -and $metrics.timestampErrors -eq 0 -and -not $metrics.memoryOverflow `
            -and @($metrics.channels).Count -eq 2
        $expectedRms = 0.25 / [Math]::Sqrt(2)
        foreach ($channel in $metrics.channels) {
            if (-not $channel.pass -or $channel.largePredictionResiduals -ne 0 -or $channel.shortWindows -lt 2 `
                -or $channel.minimumWindowToneAmplitude -lt 0.20 -or [Math]::Abs($channel.rms - $expectedRms) -gt $expectedRms * 0.2) {
                $strict = $false
            }
        }
        Record 'old-gui-to-signed-driver-capture-strict' $strict @{ process = $captureRun; metrics = $metrics; expectedToneHz = @(1000, 1040); expectedAmplitude = 0.25; expectedRms = $expectedRms }
        if (-not $ownedGui.WaitForExit(25000)) { throw 'Old GUI did not exit after its bounded Quick Connect hold' }
        $finalLog = Get-Content -LiteralPath $qcLog -Raw
        Record 'old-gui-quick-connect-real-exit' ($ownedGui.ExitCode -eq 0 -and $finalLog -match 'QC DONE' -and $finalLog -notmatch '(?m)^FAIL ') @{ exitCode = $ownedGui.ExitCode; log = $qcLog }
        $residual = @(Get-CimInstance Win32_Process -Filter "Name='NLMatrixRouter.exe'" | Where-Object { $_.ExecutablePath -eq $routerExe })
        Record 'old-gui-released-colocated-engine' ($residual.Count -eq 0) @{ residualProcesses = $residual.Count }
    } finally {
        if (-not $ownedGui.HasExited) {
            & taskkill.exe /PID $ownedGui.Id /T /F 2>&1 | Out-Null
            [void]$ownedGui.WaitForExit(5000)
        }
        $ownedGui.Dispose()
    }
}

$before = @(Get-UserState)
try {
    if (-not (Test-Path -LiteralPath $uiExe -PathType Leaf)) { throw 'NLMatrixUI.exe must be in LabDirectory' }
    if (-not (Test-Path -LiteralPath $routerExe -PathType Leaf)) { throw 'NLMatrixRouter.exe must be colocated with NLMatrixUI.exe' }
    $uiMarkers = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($uiExe))
    if (-not $uiMarkers.Contains('--independent-test') -or -not $uiMarkers.Contains('legacy-independent.json')) {
        throw 'Selected NLMatrixUI does not contain the dedicated independent-test command; refusing to start a regular legacy session'
    }
    $uiMarkers = $null
    # Another old GUI instance can intercept command-line arguments globally.
    # Leave every pre-existing application alone and report an explicit failure.
    $existingGui = @(Get-CimInstance Win32_Process -Filter "Name='NLMatrixUI.exe'" -ErrorAction Stop)
    if ($existingGui.Count -gt 0) { throw 'An NLMatrixUI instance is already running; isolated legacy test was not started' }
    $identity = @($uiExe, $routerExe | ForEach-Object {
        $item = Get-Item -LiteralPath $_
        [ordered]@{ name = $item.Name; path = $item.FullName; bytes = $item.Length; sha256 = (Get-FileHash -LiteralPath $_ -Algorithm SHA256).Hash; fileVersion = $item.VersionInfo.FileVersion; productVersion = $item.VersionInfo.ProductVersion }
    })
    Save-Json (Join-Path $output 'binary-identity.json') $identity
    # NLMatrixUI has no --buildinfo-only command. Reading version resources is
    # safe; passing an unrecognised flag would start its regular session.
    $buildInfo = Run-Owned 'router-buildinfo' $routerExe @('--buildinfo') 10
    Record 'colocated-router-buildinfo' ($buildInfo.exitCode -eq 0 -and -not $buildInfo.timedOut) $buildInfo
    $run = Run-Owned 'legacy-independent' $uiExe @('--independent-test', $artifactDirectory) 30
    $logPath = Join-Path $artifactDirectory 'legacy-independent.log'
    $log = if (Test-Path -LiteralPath $logPath) { Get-Content -LiteralPath $logPath -Raw } else { '' }
    $passLines = @($log -split '\r?\n' | Where-Object { $_ -like 'PASS *' })
    Record 'legacy-production-profile-and-router' ($run.exitCode -eq 0 -and -not $run.timedOut -and $passLines.Count -ge 8 -and $log -match '(?m)^RESULT PASS\s*$' -and $log -notmatch '(?m)^FAIL ') @{ process = $run; passedChecks = $passLines.Count; log = $logPath }
    $profilePath = Join-Path $artifactDirectory 'legacy-independent.json'
    $profile = Get-Content -LiteralPath $profilePath -Raw | ConvertFrom-Json
    $offlineProfile = $profile.graphClock -eq 'independent' -and [string]::IsNullOrEmpty($profile.asio) -and @($profile.sources | Where-Object type -ne 'test').Count -eq 0 -and @($profile.destinations | Where-Object type -ne 'null').Count -eq 0
    Record 'test-profile-has-no-audio-device-routes' $offlineProfile @{ profile = $profilePath; graphClock = $profile.graphClock; graphRate = $profile.graphSampleRate; graphBuffer = $profile.graphBuffer }
    $routerOutput = Get-Content -LiteralPath (Join-Path $artifactDirectory 'legacy-router-output.log')
    $meters = @($routerOutput | Where-Object { $_ -like 'METERS *' } | ForEach-Object { $_.Substring(7) | ConvertFrom-Json })
    $healthy = @($meters | Where-Object { $_.engineHealthy -and $_.graphClock -eq 'independent' -and $_.callbacks -gt 10 }).Count -gt 0
    $activeDeviceFormats = @($meters | ForEach-Object { $_.devices } | Where-Object { $_.rate -gt 0 -or $_.buffer -gt 0 })
    if ($healthy -and $offlineProfile -and $activeDeviceFormats.Count -eq 0) { $audioOpened = $false }
    elseif ($activeDeviceFormats.Count -gt 0) { $audioOpened = $true }
    Record 'independent-clock-healthy-no-opened-asio-device' ($healthy -and $activeDeviceFormats.Count -eq 0) @{ meterSamples = $meters.Count; openedDeviceFormats = $activeDeviceFormats.Count }
    Record 'legacy-full-selftest-safely-omitted' $true @{ reason = 'No supported --prefs-dir/profile-dir isolation; full --selftest can open saved operator audio routes and write last_session_profile.json'; guiBuildInfo = 'Not invoked: unsupported; binary version resources recorded instead' }
    $specPath = Join-Path $lab 'run-spec.json'
    if (Test-Path -LiteralPath $specPath -PathType Leaf) {
        $spec = Get-Content -LiteralPath $specPath -Raw | ConvertFrom-Json
        Run-QuickConnectPair $spec
    } else {
        Record 'real-quick-connect-not-requested' $true @{ reason = 'No run-spec.json; only offline checks ran' }
    }
} catch {
    $failure = $_.Exception.Message
    Record 'legacy-worker-completed' $false @{ error = $failure }
} finally {
    $after = @(Get-UserState)
    Save-Json (Join-Path $output 'user-state-before.json') $before
    Save-Json (Join-Path $output 'user-state-after.json') $after
    $unchanged = ($before | ConvertTo-Json -Compress) -ceq ($after | ConvertTo-Json -Compress)
    Record 'saved-preferences-profile-layout-unchanged' $unchanged @{}
    $passed = @($checks | Where-Object { -not $_.pass }).Count -eq 0 -and -not $failure
    Save-Json (Join-Path $output 'summary.json') ([ordered]@{
        suite = 'legacy-windows-ui'; verdict = $(if ($passed) { 'PASS' } else { 'FAIL' }); pass = $passed
        startedAt = $started; finishedAt = [DateTimeOffset]::Now.ToString('o'); error = $failure
        labDirectory = $lab; artifactDirectory = $artifactDirectory; audioOpened = $audioOpened
        installsPerformed = $false; bcdChangesRequested = $false; audioDefaultsChanged = $false
        fullSelftestExecuted = $false; checks = @($checks.ToArray())
        quickConnectExecuted = $quickConnectExecuted
    })
}
if ($passed) { exit 0 }
exit 1
