#requires -Version 5.1
<#
.SYNOPSIS
Tests the NL router through an explicitly selected installed render/capture pair.
.DESCRIPTION
Writes bounded diagnostic tones only to RenderEndpoint. CaptureEndpoint must be
the intended paired input. No device installation, defaults, formats or physical
ASIO routes are changed. Choose a virtual pair whose routing is understood.
All audio samples remain in memory in NLMatrixEndpointCheck; only metrics persist.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidateNotNullOrEmpty()][string]$RenderEndpoint,
    [Parameter(Mandatory)][ValidateNotNullOrEmpty()][string]$CaptureEndpoint,
    [string]$RouterExe = '',
    [string]$EndpointCheckExe = '',
    [string]$OutDirectory = '',
    [ValidateRange(0, 20)][int]$SoakSeconds = 10
)

$ErrorActionPreference = 'Stop'
$workspaceRoot = Split-Path -Parent $PSScriptRoot
if (!$RouterExe) { $RouterExe = Join-Path $workspaceRoot 'app/build/NLMatrixRouter_artefacts/Release/NLMatrixRouter.exe' }
if (!$EndpointCheckExe) { $EndpointCheckExe = Join-Path $workspaceRoot 'app/build/NLMatrixEndpointCheck.exe' }
$RouterExe = (Resolve-Path -LiteralPath $RouterExe).Path
$EndpointCheckExe = (Resolve-Path -LiteralPath $EndpointCheckExe).Path
if (!$OutDirectory) {
    $runName = (Get-Date -Format 'yyyyMMdd-HHmmss-fff') + '-' + [guid]::NewGuid().ToString('N').Substring(0, 8)
    $OutDirectory = Join-Path $workspaceRoot ('reports/signed-endpoint-route/' + $runName)
}
$OutDirectory = [IO.Path]::GetFullPath($OutDirectory)
if (Test-Path -LiteralPath $OutDirectory) { throw "Use a new output directory: $OutDirectory" }
[void](New-Item -ItemType Directory -Path $OutDirectory)
$script:phases = [Collections.Generic.List[object]]::new()
$script:ownedProcesses = [Collections.Generic.List[Diagnostics.Process]]::new()
$script:routerProcess = $null
$script:routerGeneration = 0
$script:configPath = Join-Path $OutDirectory 'router.json'
$script:controlPath = Join-Path $OutDirectory 'router-control.txt'
$script:config = $null
$routerHash = (Get-FileHash -LiteralPath $RouterExe -Algorithm SHA256).Hash.ToLowerInvariant()
$checkHash = (Get-FileHash -LiteralPath $EndpointCheckExe -Algorithm SHA256).Hash.ToLowerInvariant()
$failure = $null
$startedAt = [DateTimeOffset]::Now.ToString('o')

function Write-AtomicText([string]$Path, [string]$Text) {
    $temporary = $Path + '.tmp-' + [guid]::NewGuid().ToString('N')
    [IO.File]::WriteAllText($temporary, $Text, [Text.UTF8Encoding]::new($false))
    # File.Move(source, destination, overwrite) requires modern .NET. Keep the
    # same atomic publish on Windows PowerShell 5.1 / .NET Framework in the VM.
    if ([IO.File]::Exists($Path)) {
        # PS5.1 binds ordinary $null to an empty string for this string
        # overload. NullString produces the null backup path .NET requires.
        [IO.File]::Replace($temporary, $Path, [System.Management.Automation.Language.NullString]::Value)
    }
    else { [IO.File]::Move($temporary, $Path) }
}

function Save-Config([string]$PhaseName) {
    $json = $script:config | ConvertTo-Json -Depth 20
    Write-AtomicText $script:configPath $json
    [IO.File]::WriteAllText((Join-Path $OutDirectory ($PhaseName + '.config.json')), $json, [Text.UTF8Encoding]::new($false))
}

function Invoke-EndpointCheck([string]$Name, [string[]]$Arguments) {
    $outputPath = Join-Path $OutDirectory ($Name + '.json')
    $stderrPath = Join-Path $OutDirectory ($Name + '.stderr.log')
    & $EndpointCheckExe @Arguments 2> $stderrPath | Set-Content -LiteralPath $outputPath -Encoding utf8
    $resultCode = $LASTEXITCODE
    $metrics = Get-Content -LiteralPath $outputPath -Raw | ConvertFrom-Json
    return [pscustomobject]@{ exitCode = $resultCode; metrics = $metrics; file = $outputPath }
}

function Assert-IdlePair([string]$PhaseName) {
    foreach ($entry in @(
        @{ name = 'render'; selector = $RenderEndpoint; direction = 'render' },
        @{ name = 'capture'; selector = $CaptureEndpoint; direction = 'capture' }
    )) {
        $result = Invoke-EndpointCheck ($PhaseName + '-' + $entry.name) @('--probe', '--endpoint', $entry.selector)
        $found = @($result.metrics.endpoints | Where-Object { $_.direction -eq $entry.direction })
        if ($result.exitCode -ne 0 -or $found.Count -ne 1 -or !$found[0].sessionsKnown -or $found[0].activeOtherSessions -ne 0) {
            throw "Endpoint preflight refused: $($entry.name) is ambiguous, unavailable, active or session state is unknown"
        }
        if ($found[0].mixFormat.channels -ne 2 -or !$found[0].mixFormat.codecSupported) {
            throw 'This two-channel routing scenario needs a supported stereo shared-mode mix format'
        }
        # Pass the resolved exact name: the router backend currently selects
        # its WASAPI device by name, while the independent capture accepts IDs.
        if ($entry.name -eq 'render') { $script:resolvedRenderName = $found[0].name }
        else { $script:resolvedCaptureId = $found[0].id }
    }
}

function Assert-OwnRouterRunning {
    if (!$script:routerProcess -or $script:routerProcess.HasExited) {
        throw 'The router process owned by this test exited before capture'
    }
}

function Start-OwnRouter([string]$Name) {
    if ((Get-FileHash -LiteralPath $RouterExe -Algorithm SHA256).Hash.ToLowerInvariant() -ne $routerHash) {
        throw 'Router executable changed during the run'
    }
    if (Test-Path -LiteralPath $script:controlPath) { Remove-Item -LiteralPath $script:controlPath }
    ++$script:routerGeneration
    $prefix = Join-Path $OutDirectory ('router-' + $script:routerGeneration + '-' + $Name)
    $arguments = @('--config', ('"{0}"' -f $script:configPath), '--control', ('"{0}"' -f $script:controlPath),
        '--telemetry', ('"{0}"' -f ($prefix + '.telemetry.log')), '--seconds', '120')
    $script:routerProcess = Start-Process -FilePath $RouterExe -ArgumentList $arguments -WindowStyle Hidden -PassThru `
        -RedirectStandardOutput ($prefix + '.stdout.log') -RedirectStandardError ($prefix + '.stderr.log')
    # Cache the handle for reliable ExitCode on Windows PowerShell 5.1.
    $null = $script:routerProcess.Handle
    $script:ownedProcesses.Add($script:routerProcess)
    Start-Sleep -Seconds 2
    Assert-OwnRouterRunning
}

function Stop-OwnRouter([string]$Name) {
    Assert-OwnRouterRunning
    Write-AtomicText $script:controlPath 'stop'
    if (!$script:routerProcess.WaitForExit(10000)) { throw 'Router did not stop gracefully within 10 seconds' }
    $exitCode = $script:routerProcess.ExitCode
    $phase = [pscustomobject]@{ name = $Name; pass = ($exitCode -eq 0); exitCode = $exitCode; processId = $script:routerProcess.Id }
    $script:phases.Add($phase)
    Write-Host ($Name + ': ' + $(if ($phase.pass) { 'PASS' } else { 'FAIL' }))
    if (!$phase.pass) { throw "Router stop returned $exitCode" }
    $script:routerProcess = $null
}

function Observe-Phase([string]$Name, [double]$Level, [double]$ExpectedRms, [int]$Seconds = 3, [double]$Base = 1000.0, [double]$AdditionalBase = 0, [switch]$Stopped) {
    if (!$Stopped) { Assert-OwnRouterRunning }
    if ((Get-FileHash -LiteralPath $EndpointCheckExe -Algorithm SHA256).Hash.ToLowerInvariant() -ne $checkHash) {
        throw 'Independent endpoint checker changed during the run'
    }
    $captureInvocationAt = [DateTimeOffset]::Now.ToString('o')
    $result = Invoke-EndpointCheck $Name @('--observe-capture', '--capture', $script:resolvedCaptureId,
        '--seconds', $Seconds.ToString([Globalization.CultureInfo]::InvariantCulture),
        '--base-frequency', $Base.ToString([Globalization.CultureInfo]::InvariantCulture), '--frequency-step', '40',
        '--settle-ms', '1000', '--additional-base-frequency', $AdditionalBase.ToString([Globalization.CultureInfo]::InvariantCulture),
        '--expect-level', $Level.ToString([Globalization.CultureInfo]::InvariantCulture))
    $metrics = $result.metrics
    $rmsValues = @($metrics.channels | ForEach-Object { [double]$_.rms })
    $rmsPass = $rmsValues.Count -eq 2
    foreach ($rms in $rmsValues) {
        if ($ExpectedRms -gt 0) { $rmsPass = $rmsPass -and ([Math]::Abs($rms - $ExpectedRms) -lt $ExpectedRms * 0.15) }
        else { $rmsPass = $rmsPass -and ($rms -lt 0.0001) }
    }
    # A correctly loud RMS can hide discontinuous phase or duplicated/dropped
    # waveform segments. Require full-capture recurrence and short-window
    # checks for phases containing one pure sine per channel. The full-mix
    # phases intentionally contain another frequency, so that recurrence does
    # not apply to them; they still require capture continuity and correct RMS.
    $pureTone = $Level -gt 0 -and [Math]::Abs($ExpectedRms - $Level / [Math]::Sqrt(2)) -lt 0.0000001
    $continuityRequired = $pureTone -or $AdditionalBase -gt 0
    $continuityPass = $true
    if ($continuityRequired) {
        foreach ($channel in @($metrics.channels)) {
            if ($null -eq $channel.largePredictionResiduals -or $channel.largePredictionResiduals -ne 0 `
                -or $channel.shortWindows -lt 2 -or $channel.minimumWindowToneAmplitude -lt $Level * 0.8) {
                $continuityPass = $false
            }
        }
    }
    $phase = [pscustomobject]@{
        name = $Name; pass = ($result.exitCode -eq 0 -and $metrics.pass -and $rmsPass -and $continuityPass)
        captureInvocationAt = $captureInvocationAt; captureFinishedAt = [DateTimeOffset]::Now.ToString('o')
        exitCode = $result.exitCode; expectedLevel = $Level; expectedRms = $ExpectedRms
        pureToneContinuityRequired = $pureTone; additionalToneBaseFrequency = $AdditionalBase
        continuityPass = $continuityPass; captureSettleMs = 1000; startupTransient = $metrics.startupTransient
        meanRms = ($rmsValues | Measure-Object -Average).Average; measurements = $result.file; metrics = $metrics
    }
    $script:phases.Add($phase)
    Write-Host ($Name + ': ' + $(if ($phase.pass) { 'PASS' } else { 'FAIL' }) + ' RMS=' + $phase.meanRms)
    if (!$phase.pass) { throw "Phase $Name failed; stopping further audio tests" }
    return $phase
}

try {
    Assert-IdlePair 'preflight'
    $script:config = [ordered]@{
        version = 3; name = 'NL signed endpoint route diagnostic'; asio = ''; devices = @()
        graphClock = 'independent'; graphSampleRate = 48000; graphBuffer = 256
        engine = @{ bufferMode = 'balanced' }
        sources = @(
            [ordered]@{ id = 'local'; name = 'Local diagnostic'; type = 'test'; channels = @(0, 1); baseFrequency = 1000; level = 0.10; gainDb = 0; muted = $false; enabled = $true },
            [ordered]@{ id = 'return'; name = 'Remote return diagnostic'; type = 'test'; channels = @(0, 1); baseFrequency = 1700; level = 0.10; gainDb = 0; muted = $false; enabled = $true }
        )
        destinations = @([ordered]@{ id = 'send'; type = 'render'; endpoint = $script:resolvedRenderName; channels = @(0, 1); gainDb = 0; muted = $false; enabled = $true; mixMinus = @('return') })
        routes = @(
            @{ source = 'local'; destination = 'send'; gainDb = 0; channelMap = @(0, 1); enabled = $true },
            @{ source = 'return'; destination = 'send'; gainDb = 0; channelMap = @(0, 1); enabled = $true }
        )
    }
    Save-Config 'baseline'
    $validateOut = Join-Path $OutDirectory 'config-validate.stdout.log'
    & $RouterExe --config $script:configPath --validate 2> (Join-Path $OutDirectory 'config-validate.stderr.log') | Set-Content -LiteralPath $validateOut
    if ($LASTEXITCODE -ne 0) { throw 'Router rejected test configuration before starting audio' }
    Assert-IdlePair 'before-start'
    Start-OwnRouter '48k'
    $baseline = Observe-Phase 'baseline-n-minus-1' 0.10 (0.10 / [Math]::Sqrt(2))

    $script:config.destinations[0].gainDb = -12
    Save-Config 'gain-minus12'
    Start-Sleep -Seconds 1
    $gain = 0.10 * [Math]::Pow(10.0, -12.0 / 20.0)
    $null = Observe-Phase 'gain-minus12' $gain ($gain / [Math]::Sqrt(2))

    $script:config.destinations[0].muted = $true
    Save-Config 'mute'
    Start-Sleep -Seconds 1
    $null = Observe-Phase 'mute' 0 0

    $script:config.destinations[0].muted = $false
    $script:config.destinations[0].gainDb = 0
    Save-Config 'unmute'
    Start-Sleep -Seconds 1
    $null = Observe-Phase 'unmute' 0.10 (0.10 / [Math]::Sqrt(2))

    $script:config.destinations[0].mixMinus = @()
    Save-Config 'full-mix'
    Start-Sleep -Seconds 1
    $fullMix = Observe-Phase 'full-mix-local' 0.10 0.10 -AdditionalBase 1700
    $null = Observe-Phase 'full-mix-return' 0.10 0.10 -Base 1700 -AdditionalBase 1000

    $script:config.destinations[0].mixMinus = @('return')
    Save-Config 'restore-n-minus-1'
    Start-Sleep -Seconds 1
    $restored = Observe-Phase 'restored-n-minus-1' 0.10 (0.10 / [Math]::Sqrt(2))
    $deltaDb = 20.0 * [Math]::Log10($fullMix.meanRms / $restored.meanRms)
    $deltaPass = [Math]::Abs($deltaDb - 3.01029995664) -lt 0.7
    $script:phases.Add([pscustomobject]@{ name = 'mix-minus-energy-difference'; pass = $deltaPass; deltaDb = $deltaDb; expectedDb = 3.01029995664 })
    if (!$deltaPass) { throw 'Mix-minus energy difference is inconsistent with removing the equally loud return tone' }

    Stop-OwnRouter 'graceful-stop-48k'
    Start-Sleep -Seconds 1
    $null = Observe-Phase 'silence-after-stop' 0 0 -Stopped

    Assert-IdlePair 'before-src-restart'
    $script:config.graphSampleRate = 44100
    Save-Config 'src-44100-to-endpoint'
    Start-OwnRouter '44100'
    $null = Observe-Phase 'src-44100-to-endpoint' 0.10 (0.10 / [Math]::Sqrt(2))
    if ($SoakSeconds -gt 0) {
        $null = Observe-Phase 'bounded-soak' 0.10 (0.10 / [Math]::Sqrt(2)) -Seconds $SoakSeconds
    }
    Stop-OwnRouter 'graceful-stop-44100'
    Assert-IdlePair 'postflight'
}
catch {
    $failure = $_.Exception.Message
    Write-Warning $failure
}
finally {
    foreach ($ownedProcess in $script:ownedProcesses) {
        try {
            if (!$ownedProcess.HasExited) {
                Write-AtomicText $script:controlPath 'stop'
                if (!$ownedProcess.WaitForExit(3000)) { $ownedProcess.Kill(); [void]$ownedProcess.WaitForExit(3000) }
            }
        } catch { if (!$failure) { $failure = 'Owned router cleanup failed: ' + $_.Exception.Message } }
        $ownedProcess.Dispose()
    }
    $allPassed = (!$failure -and $script:phases.Count -gt 0 -and @($script:phases | Where-Object { !$_.pass }).Count -eq 0)
    $startupPhases = @($script:phases | Where-Object { $_.startupTransient } | ForEach-Object { $_.name })
    $status = if (!$allPassed) { 'FAIL' } elseif ($startupPhases.Count) { 'PASS_WITH_STARTUP_TRANSIENTS' } else { 'PASS' }
    $summary = [ordered]@{
        pass = $allPassed; status = $status; startupTransientPhases = $startupPhases; captureSettleMs = 1000
        startedAt = $startedAt; finishedAt = [DateTimeOffset]::Now.ToString('o'); error = $failure
        renderEndpoint = $RenderEndpoint; captureEndpoint = $CaptureEndpoint
        router = @{ path = $RouterExe; sha256 = $routerHash }; endpointCheck = @{ path = $EndpointCheckExe; sha256 = $checkHash }
        independentCapture = $true; loopback = $false; ownRouterProcessesOnly = $true
        samplesPersisted = $false; devicesReconfigured = $false; phases = @($script:phases.ToArray())
    }
    $summaryPath = Join-Path $OutDirectory 'summary.json'
    Write-AtomicText $summaryPath ($summary | ConvertTo-Json -Depth 30)
    Write-Host ('Summary: ' + $summaryPath)
}
if (!$summary.pass) { exit 1 }
exit 0
