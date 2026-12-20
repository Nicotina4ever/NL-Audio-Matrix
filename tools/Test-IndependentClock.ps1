#requires -Version 5.1
<#
.SYNOPSIS
    Checks the independent graph clock and mix-minus without opening audio hardware.
.DESCRIPTION
    Runs test oscillators into a four-channel null destination and one explicitly
    nonexistent render endpoint. No ASIO device is selected in positive runs.
    Invalid configurations use --validate; the missing-master test names a unique
    nonexistent ASIO driver. Does not install drivers or change endpoint defaults.
    Creates configs, stdout/stderr, METERS JSONL, and summary.json in OutputDir.
    Signal checks prove internal graph levels, not endpoint samples or audible output.
#>
[CmdletBinding()]
param(
    [string]$RouterExe = '',
    [string]$OutputDir = '',
    [ValidateRange(4, 6)][int]$Seconds = 4
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$workspace = Split-Path -Parent $PSScriptRoot
if (-not $RouterExe) {
    $RouterExe = Join-Path $workspace 'app\build\NLMatrixRouter_artefacts\Release\NLMatrixRouter.exe'
}
$RouterExe = (Resolve-Path -LiteralPath $RouterExe).Path
if (-not $OutputDir) {
    $OutputDir = Join-Path $workspace ('reports\independent-clock\' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
}
$OutputDir = [IO.Path]::GetFullPath($OutputDir)
New-Item -ItemType Directory -Path $OutputDir -Force | Out-Null
$utf8 = New-Object Text.UTF8Encoding($false)
$initialHash = (Get-FileHash -LiteralPath $RouterExe -Algorithm SHA256).Hash
$caseResults = New-Object 'System.Collections.Generic.List[object]'
$missingEndpoint = '__NL_CLOCK_TEST_NO_ENDPOINT_' + [guid]::NewGuid().ToString('N')
$missingAsio = '__NL_CLOCK_TEST_NO_ASIO_' + [guid]::NewGuid().ToString('N')

function Save-Text([string]$Path, [string]$Content) {
    [IO.File]::WriteAllText($Path, $Content, $utf8)
}

function New-GraphConfig([bool]$ExcludeReturn) {
    $destination = [ordered]@{
        id = 'sink'; type = 'null'; channels = @(0, 1, 2, 3); enabled = $true
    }
    if ($ExcludeReturn) { $destination['mixMinus'] = @('return') }
    return [ordered]@{
        version = 3; name = 'Independent graph offline proof'
        graphClock = 'independent'; graphSampleRate = 48000; graphBuffer = 256
        asio = ''; devices = @(); buses = @()
        sources = @(
            [ordered]@{ id = 'local'; type = 'test'; channels = @(0, 1, 2, 3); baseFrequency = 300; level = 0.25; enabled = $true },
            [ordered]@{ id = 'return'; type = 'test'; channels = @(0, 1, 2, 3); baseFrequency = 680; level = 0.25; enabled = $true }
        )
        destinations = @(
            $destination,
            [ordered]@{ id = 'absent-render'; type = 'render'; endpoint = $missingEndpoint; channels = @(0, 1); enabled = $true }
        )
        routes = @(
            [ordered]@{ source = 'local'; destination = 'sink'; gainDb = 0 },
            [ordered]@{ source = 'return'; destination = 'sink'; gainDb = 0 },
            [ordered]@{ source = 'local'; destination = 'absent-render'; gainDb = 0 }
        )
    }
}

function Invoke-RouterCase([string]$Name, $Config, [bool]$ValidateOnly) {
    $configPath = Join-Path $OutputDir ($Name + '.json')
    $telemetryPath = Join-Path $OutputDir ($Name + '.meters.jsonl')
    Save-Text $configPath ($Config | ConvertTo-Json -Depth 14)
    # Windows filenames cannot contain a quote; these arguments contain only
    # controlled switches, integer duration, and fully quoted absolute filenames.
    $argsText = '--config "' + $configPath + '"'
    if ($ValidateOnly) {
        $argsText += ' --validate'
    } else {
        $argsText += ' --seconds ' + $Seconds + ' --telemetry "' + $telemetryPath + '"'
    }
    $info = New-Object Diagnostics.ProcessStartInfo
    $info.FileName = $RouterExe
    $info.Arguments = $argsText
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $true
    $info.RedirectStandardOutput = $true
    $info.RedirectStandardError = $true
    $process = New-Object Diagnostics.Process
    $process.StartInfo = $info
    $watch = [Diagnostics.Stopwatch]::StartNew()
    $timedOut = $false
    try {
        if (-not $process.Start()) { throw "Could not start case $Name" }
        $stdoutTask = $process.StandardOutput.ReadToEndAsync()
        $stderrTask = $process.StandardError.ReadToEndAsync()
        $timeoutMs = if ($ValidateOnly) { 10000 } else { ($Seconds + 15) * 1000 }
        if (-not $process.WaitForExit($timeoutMs)) {
            $timedOut = $true
            # This is only the process created above, never another router session.
            $process.Kill()
            if (-not $process.WaitForExit(5000)) { throw "Owned case $Name did not stop after timeout" }
        }
        $stdout = $stdoutTask.GetAwaiter().GetResult()
        $stderr = $stderrTask.GetAwaiter().GetResult()
        $exitCode = $process.ExitCode
    } finally {
        $watch.Stop()
        $process.Dispose()
    }
    Save-Text (Join-Path $OutputDir ($Name + '.stdout.log')) $stdout
    Save-Text (Join-Path $OutputDir ($Name + '.stderr.log')) $stderr
    return [pscustomobject]@{
        name = $Name; exitCode = $exitCode; timedOut = $timedOut
        elapsedSeconds = $watch.Elapsed.TotalSeconds; stdout = $stdout; stderr = $stderr
        telemetryPath = $telemetryPath
    }
}

function Add-CaseResult([string]$Name, $Checks, $Evidence) {
    $passed = @($Checks.Values | Where-Object { -not $_ }).Count -eq 0
    $caseResults.Add([ordered]@{ name = $Name; passed = $passed; checks = $Checks; evidence = $Evidence })
    Write-Host (($Name + ': ') + $(if ($passed) { 'PASS' } else { 'FAIL' }))
}

function Test-PositiveCase([string]$Name, [bool]$ExcludeReturn) {
    $run = Invoke-RouterCase $Name (New-GraphConfig $ExcludeReturn) $false
    $checks = [ordered]@{ normalExit = $run.exitCode -eq 0; boundedExit = -not $run.timedOut }
    $meters = @()
    if (Test-Path -LiteralPath $run.telemetryPath) {
        $meters = @(Get-Content -LiteralPath $run.telemetryPath |
            Where-Object { $_.StartsWith('METERS ') } |
            ForEach-Object { $_.Substring(7) | ConvertFrom-Json })
    }
    $steady = @($meters | Where-Object { [double]$_.uptimeS -ge 1.0 })
    $checks['telemetryAfterWarmup'] = $steady.Count -ge 3
    $evidence = [ordered]@{ exitCode = $run.exitCode; elapsedSeconds = $run.elapsedSeconds; meterRecords = $meters.Count }
    if ($steady.Count -gt 0) {
        $last = $steady[-1]
        $checks['independentClock'] = @($steady | Where-Object { $_.graphClock -ne 'independent' -or $_.asio -ne '' }).Count -eq 0
        $checks['healthyThroughoutSteadyRun'] = @($steady | Where-Object { -not $_.engineHealthy -or $_.asioError }).Count -eq 0
        $checks['requestedFormat'] = $last.engineRate -eq 48000 -and $last.engineBuffer -eq 256
        $checks['clockAdvances'] = [long]$last.framesProcessed -gt (48000 * ($Seconds - 1.5)) -and [long]$last.callbacks -gt 100
        $checks['framesFollowTime'] = [math]::Abs([double]$last.framesProcessed - [double]$last.expectedFrames) -lt (48000 * 0.35)
        $checks['framesMonotonic'] = $true
        for ($i = 1; $i -lt $steady.Count; $i++) {
            if ([long]$steady[$i].framesProcessed -le [long]$steady[$i - 1].framesProcessed) { $checks['framesMonotonic'] = $false }
        }
        $sink = @($last.nodes | Where-Object { $_.id -eq 'sink' })
        $absent = @($last.nodes | Where-Object { $_.id -eq 'absent-render' })
        $checks['nullDestinationOnline'] = $sink.Count -eq 1 -and $sink[0].online
        $checks['missingEndpointStaysOffline'] = $absent.Count -eq 1 -and -not $absent[0].online
        $checks['fourChannelsPresent'] = $sink.Count -eq 1 -and @($sink[0].channels).Count -eq 4
        if ($sink.Count -eq 1) {
            $minimumPeak = if ($ExcludeReturn) { 0.23 } else { 0.43 }
            $maximumPeak = if ($ExcludeReturn) { 0.26 } else { 0.51 }
            $checks['everyChannelHasExpectedSignal'] = @($sink[0].channels | Where-Object {
                [double]$_ -lt $minimumPeak -or [double]$_ -gt $maximumPeak
            }).Count -eq 0
            $expectedRmsDb = if ($ExcludeReturn) { -15.0515 } else { -12.0412 }
            $checks['expectedRmsLeftAndRight'] = [math]::Abs([double]$sink[0].rmsL - $expectedRmsDb) -lt 0.8 -and [math]::Abs([double]$sink[0].rmsR - $expectedRmsDb) -lt 0.8
            $evidence['rmsL'] = $sink[0].rmsL
            $evidence['rmsR'] = $sink[0].rmsR
            $evidence['channelPeaks'] = $sink[0].channels
        }
        $evidence['framesProcessed'] = $last.framesProcessed
        $evidence['callbacks'] = $last.callbacks
        $evidence['expectedFrames'] = $last.expectedFrames
        $evidence['schedulerMissedPeriods'] = $last.schedulerMissedPeriods
    }
    Add-CaseResult $Name $checks $evidence
    return $evidence
}

try {
    $both = Test-PositiveCase 'two-source-four-channel' $false
    $minus = Test-PositiveCase 'mix-minus-four-channel' $true
    $mixCheck = [ordered]@{ returnExcluded = $false }
    if ($both.Contains('rmsL') -and $minus.Contains('rmsL')) {
        $differenceDb = [double]$both['rmsL'] - [double]$minus['rmsL']
        $mixCheck['returnExcluded'] = [math]::Abs($differenceDb - 3.0103) -lt 0.8
    } else { $differenceDb = $null }
    Add-CaseResult 'mix-minus-level-difference' $mixCheck @{ differenceDb = $differenceDb }

    $negativeCases = @(
        @{ name = 'invalid-clock'; key = 'graphClock'; value = 'independant'; pattern = 'graphClock must be' },
        @{ name = 'invalid-rate-nan'; key = 'graphSampleRate'; value = 'NaN'; pattern = 'graphSampleRate must be' },
        @{ name = 'invalid-rate-zero'; key = 'graphSampleRate'; value = 0; pattern = 'graphSampleRate must be' },
        @{ name = 'invalid-rate-high'; key = 'graphSampleRate'; value = 768000; pattern = 'graphSampleRate must be' },
        @{ name = 'invalid-buffer-low'; key = 'graphBuffer'; value = 1; pattern = 'graphSampleRate must be' },
        @{ name = 'invalid-buffer-high'; key = 'graphBuffer'; value = 16384; pattern = 'graphSampleRate must be' },
        @{ name = 'invalid-period-too-short'; key = 'graphBuffer'; value = 16; pattern = 'graphSampleRate must be' },
        @{ name = 'invalid-period-too-long'; key = 'graphBuffer'; value = 8192; pattern = 'graphSampleRate must be' }
    )
    foreach ($testCase in $negativeCases) {
        $config = New-GraphConfig $false
        $config[$testCase.key] = $testCase.value
        $run = Invoke-RouterCase $testCase.name $config $true
        $checks = [ordered]@{
            rejected = $run.exitCode -ne 0
            boundedExit = -not $run.timedOut
            expectedDiagnostic = ($run.stdout + $run.stderr) -match $testCase.pattern
        }
        Add-CaseResult $testCase.name $checks @{ exitCode = $run.exitCode; elapsedSeconds = $run.elapsedSeconds }
    }
    $config = New-GraphConfig $false
    $config['graphClock'] = 'asio'
    $config['asio'] = $missingAsio
    $run = Invoke-RouterCase 'missing-asio-master' $config $false
    Add-CaseResult 'missing-asio-master' ([ordered]@{
        rejected = $run.exitCode -ne 0; boundedExit = -not $run.timedOut
        expectedDiagnostic = ($run.stdout + $run.stderr) -match 'ASIO device not found'
    }) @{ exitCode = $run.exitCode; elapsedSeconds = $run.elapsedSeconds; selectedAsio = $missingAsio }

    $config = New-GraphConfig $false
    $config.sources[0]['type'] = 'asio-in'
    $run = Invoke-RouterCase 'unbound-asio-source-independent' $config $true
    Add-CaseResult 'unbound-asio-source-independent' ([ordered]@{
        rejected = $run.exitCode -ne 0; boundedExit = -not $run.timedOut
        expectedDiagnostic = ($run.stdout + $run.stderr) -match 'explicit ASIO deviceId'
    }) @{ exitCode = $run.exitCode; elapsedSeconds = $run.elapsedSeconds }
} catch {
    Add-CaseResult 'harness-completion' ([ordered]@{ completed = $false }) @{ error = $_.Exception.Message }
} finally {
    $finalHash = (Get-FileHash -LiteralPath $RouterExe -Algorithm SHA256).Hash
    Add-CaseResult 'binary-unchanged' ([ordered]@{ unchanged = $initialHash -eq $finalHash }) @{ initialSha256 = $initialHash; finalSha256 = $finalHash }
    $passed = @($caseResults | Where-Object { -not $_.passed }).Count -eq 0
    $summary = [ordered]@{
        suite = 'independent-clock-offline'; verdict = $(if ($passed) { 'PASS' } else { 'FAIL' })
        router = $RouterExe; routerSha256 = $initialHash; secondsPerPositiveCase = $Seconds
        missingRenderEndpoint = $missingEndpoint; physicalAudioOpenRequested = $false
        scope = 'Internal clock, four-channel signal levels, mix-minus, absent endpoint, configuration rejection. No endpoint sample capture or hardware coexistence proof.'
        cases = @($caseResults.ToArray()); evidenceDirectory = $OutputDir
    }
    Save-Text (Join-Path $OutputDir 'summary.json') ($summary | ConvertTo-Json -Depth 16)
    Write-Host ('Evidence: ' + (Join-Path $OutputDir 'summary.json'))
}
if ($passed) { exit 0 }
exit 1
