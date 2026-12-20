#requires -Version 5.1
<#
.SYNOPSIS
    Exports mixer project models and validates router configs without opening audio.
.DESCRIPTION
    Uses only NL Audio Mixer's --export-engine-config and router --validate.
    All inputs, outputs and evidence stay in the selected test output directory.
    ASIO and render names are random nonexistent names. No GUI session, driver
    installation, audio stream, default endpoint or AppData write is requested.
#>
[CmdletBinding()]
param(
    [string]$MixerExe = '',
    [string]$RouterExe = '',
    [string]$OutputDir = ''
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$workspace = Split-Path -Parent $PSScriptRoot
if (-not $MixerExe) { $MixerExe = Join-Path $workspace 'app\build\NLMatrixMixer_artefacts\Release\NL Audio Mixer.exe' }
if (-not $RouterExe) { $RouterExe = Join-Path $workspace 'app\build\NLMatrixRouter_artefacts\Release\NLMatrixRouter.exe' }
$MixerExe = (Resolve-Path -LiteralPath $MixerExe).Path
$RouterExe = (Resolve-Path -LiteralPath $RouterExe).Path
if (-not $OutputDir) { $OutputDir = Join-Path $workspace ('reports\mixer-config\' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff')) }
$OutputDir = [IO.Path]::GetFullPath($OutputDir)
New-Item -ItemType Directory -Path $OutputDir -Force | Out-Null
$utf8 = New-Object Text.UTF8Encoding($false)
$cases = New-Object 'System.Collections.Generic.List[object]'
$token = [guid]::NewGuid().ToString('N')
$renderName = '__NL_CONFIG_NO_ENDPOINT_' + $token
$driverMain = '__NL_CONFIG_NO_ASIO_MAIN_' + $token
$driverExtra = '__NL_CONFIG_NO_ASIO_EXTRA_' + $token
$initialMixerHash = (Get-FileHash -LiteralPath $MixerExe -Algorithm SHA256).Hash
$initialRouterHash = (Get-FileHash -LiteralPath $RouterExe -Algorithm SHA256).Hash

function Save-Json([string]$Path, $Value) {
    [IO.File]::WriteAllText($Path, ($Value | ConvertTo-Json -Depth 16), $utf8)
}
function Add-Result([string]$Name, $Checks, $Evidence) {
    $passed = @($Checks.Values | Where-Object { -not $_ }).Count -eq 0
    $cases.Add([ordered]@{ name = $Name; passed = $passed; checks = $Checks; evidence = $Evidence })
    Write-Host ($Name + ': ' + $(if ($passed) { 'PASS' } else { 'FAIL' }))
}
function Invoke-OwnedProcess([string]$Name, [string]$Exe, [string[]]$Arguments) {
    $stdoutPath = Join-Path $OutputDir ($Name + '.stdout.log')
    $stderrPath = Join-Path $OutputDir ($Name + '.stderr.log')
    $quoted = @($Arguments | ForEach-Object { '"' + $_ + '"' })
    $watch = [Diagnostics.Stopwatch]::StartNew()
    $process = Start-Process -FilePath $Exe -ArgumentList $quoted -WindowStyle Hidden -PassThru `
        -RedirectStandardOutput $stdoutPath -RedirectStandardError $stderrPath
    $timedOut = $false
    try {
        if (-not $process.WaitForExit(10000)) {
            $timedOut = $true
            $process.Kill()
            if (-not $process.WaitForExit(5000)) { throw "Owned process '$Name' did not stop" }
        }
        $process.Refresh()
        $exitCode = $process.ExitCode
    } finally {
        $watch.Stop()
        $process.Dispose()
    }
    return [pscustomobject]@{ exitCode = $exitCode; timedOut = $timedOut; elapsedSeconds = $watch.Elapsed.TotalSeconds }
}
function New-Source([string]$Id, [string]$Type, [int]$DeviceIndex, [int]$FirstChannel, [int]$ChannelCount) {
    return [ordered]@{
        id = $Id; name = $Id; type = $Type; deviceIndex = $DeviceIndex
        firstChannel = $FirstChannel; numChannels = $ChannelCount
        endpoint = ''; process = ''; gainDb = 0; muted = $false; pan = 0; polarity = $false; enabled = $true
    }
}
function New-Project {
    $local = New-Source 'local' 'test' 0 0 2
    $local['gainDb'] = -6; $local['pan'] = -0.25; $local['polarity'] = $true
    $return = New-Source 'return' 'test' 0 0 2
    $return['gainDb'] = -9; $return['muted'] = $true; $return['enabled'] = $false
    return [ordered]@{
        name = 'NL mixer export offline check'; preset = 'custom'; asioDrivers = @(); independentClock = $false
        sampleRate = 48000; bufferSize = 256; rateAuto = $true; bufferAuto = $true; engineMode = 'balanced'
        engineAutostart = $false; closeToTray = $false
        sources = @($local, $return)
        destinations = @(
            [ordered]@{ id = 'send'; name = 'send'; type = 'render'; deviceIndex = 0; firstChannel = 0; numChannels = 4; endpoint = $renderName; role = 'send'; gainDb = -3; muted = $false; exclude = @('return') },
            [ordered]@{ id = 'monitor'; name = 'monitor'; type = 'render'; deviceIndex = 0; firstChannel = 0; numChannels = 4; endpoint = $renderName; role = 'monitor'; gainDb = -12; muted = $true; exclude = @() }
        )
    }
}
function Export-Project([string]$Name, $Project, [bool]$ExpectValid = $true) {
    $projectPath = Join-Path $OutputDir ($Name + '.project.json')
    $routerPath = Join-Path $OutputDir ($Name + '.router.json')
    Save-Json $projectPath $Project
    $run = Invoke-OwnedProcess ($Name + '-export') $MixerExe @('--export-engine-config', $projectPath, $routerPath)
    $checks = [ordered]@{ boundedExit = -not $run.timedOut }
    if (-not $ExpectValid) {
        $checks['invalidExportRejected'] = $run.exitCode -eq 2
        $checks['noOutputConfig'] = -not (Test-Path -LiteralPath $routerPath)
        Add-Result $Name $checks @{ exitCode = $run.exitCode; elapsedSeconds = $run.elapsedSeconds }
        return $null
    }
    $checks['exportSucceeded'] = $run.exitCode -eq 0
    $checks['configWritten'] = Test-Path -LiteralPath $routerPath
    $config = $null
    if ($checks['configWritten']) {
        $config = Get-Content -LiteralPath $routerPath -Raw | ConvertFrom-Json
        $validation = Invoke-OwnedProcess ($Name + '-validate') $RouterExe @('--config', $routerPath, '--validate')
        $checks['routerAcceptsExport'] = $validation.exitCode -eq 0 -and -not $validation.timedOut
    }
    Add-Result ($Name + '-export-and-validate') $checks @{ exitCode = $run.exitCode; elapsedSeconds = $run.elapsedSeconds; configPath = $routerPath }
    if ($null -eq $config) { throw "No exported config available for $Name" }
    return $config
}
function Same-Array($Actual, $Expected) { return (@($Actual) -join ',') -eq (@($Expected) -join ',') }

try {
    $project = New-Project
    $config = Export-Project 'without-asio' $project
    $local = @($config.sources | Where-Object { $_.id -eq 'local' })[0]
    $return = @($config.sources | Where-Object { $_.id -eq 'return' })[0]
    $send = @($config.destinations | Where-Object { $_.id -eq 'send' })[0]
    $monitor = @($config.destinations | Where-Object { $_.id -eq 'monitor' })[0]
    $sendRoute = @($config.routes | Where-Object { $_.source -eq 'local' -and $_.destination -eq 'send' })[0]
    Add-Result 'without-asio-fields-and-mix-minus' ([ordered]@{
        independentWithoutAsio = $config.graphClock -eq 'independent' -and $config.asio -eq '' -and @($config.devices).Count -eq 0
        graphFormatPreserved = $config.graphSampleRate -eq 48000 -and $config.graphBuffer -eq 256
        gainPanPolarityPreserved = $local.gainDb -eq -6 -and $local.pan -eq -0.25 -and $local.polarity
        muteAndEnabledPreserved = $return.muted -and -not $return.enabled
        testSourcesStereo = (Same-Array $local.channels @(0, 1)) -and (Same-Array $return.channels @(0, 1))
        renderFourChannels = (Same-Array $send.channels @(0, 1, 2, 3)) -and $send.endpoint -eq $renderName
        stereoRoutePaddedWithSilence = Same-Array $sendRoute.channelMap @(0, 1, -1, -1)
        mixMinusPreserved = Same-Array $send.mixMinus @('return')
        excludedSourceNotRouted = @($config.routes | Where-Object { $_.source -eq 'return' -and $_.destination -eq 'send' }).Count -eq 0
        allowedRoutesRemain = @($config.routes).Count -eq 3
        destinationGainMutePreserved = $send.gainDb -eq -3 -and $monitor.gainDb -eq -12 -and $monitor.muted
    }) @{ sourceCount = @($config.sources).Count; routeCount = @($config.routes).Count; channelMap = $sendRoute.channelMap }

    $project = New-Project
    $project['asioDrivers'] = @($driverMain, $driverExtra)
    $project['independentClock'] = $true
    $config = Export-Project 'independent-clock-persisted-with-asio-array' $project
    Add-Result 'explicit-independent-clock-survives-model-load' ([ordered]@{
        independentClock = $config.graphClock -eq 'independent'
        noAsioClockMaster = @($config.devices | Where-Object { $_.clockMaster }).Count -eq 0
        deviceInventoryPreserved = @($config.devices).Count -eq 2
    }) @{ graphClock = $config.graphClock }

    foreach ($autoFormat in @($true, $false)) {
        $name = if ($autoFormat) { 'asio-auto-format' } else { 'asio-manual-format' }
        $project = New-Project
        $project['asioDrivers'] = @($driverMain, $driverExtra)
        $project['sampleRate'] = 96000; $project['bufferSize'] = 512
        $project['rateAuto'] = $autoFormat; $project['bufferAuto'] = $autoFormat
        $project['sources'] = @((New-Source 'main-input' 'asio' 0 3 2), (New-Source 'extra-input' 'asio' 1 9 1))
        $project.destinations[0]['exclude'] = @()
        $project.destinations[1]['type'] = 'asio'; $project.destinations[1]['deviceIndex'] = 1
        $project.destinations[1]['firstChannel'] = 5; $project.destinations[1]['numChannels'] = 2
        $config = Export-Project $name $project
        $main = @($config.devices | Where-Object { $_.id -eq 'main' })[0]
        $extra = @($config.devices | Where-Object { $_.id -eq 'asio2' })[0]
        $mainSource = @($config.sources | Where-Object { $_.id -eq 'main-input' })[0]
        $extraSource = @($config.sources | Where-Object { $_.id -eq 'extra-input' })[0]
        $extraOutput = @($config.destinations | Where-Object { $_.id -eq 'monitor' })[0]
        $monoRoute = @($config.routes | Where-Object { $_.source -eq 'extra-input' -and $_.destination -eq 'send' })[0]
        $stereoRoute = @($config.routes | Where-Object { $_.source -eq 'main-input' -and $_.destination -eq 'send' })[0]
        $expectedRate = if ($autoFormat) { 0 } else { 96000 }
        $expectedBuffer = if ($autoFormat) { 0 } else { 512 }
        Add-Result ($name + '-device-identity-and-channel-map') ([ordered]@{
            asioClock = $config.graphClock -eq 'asio' -and $config.asio -eq $driverMain
            clockMasterMainOnly = $main.clockMaster -and -not $extra.clockMaster
            sourceDeviceBindings = $mainSource.deviceId -eq 'main' -and $extraSource.deviceId -eq 'asio2'
            sourceChannelOffsets = (Same-Array $mainSource.channels @(3, 4)) -and (Same-Array $extraSource.channels @(9))
            destinationDeviceBinding = $extraOutput.type -eq 'asio-out' -and $extraOutput.deviceId -eq 'asio2' -and (Same-Array $extraOutput.channels @(5, 6))
            driverNamesPreserved = $main.driver -eq $driverMain -and $extra.driver -eq $driverExtra
            requestedFormatSemantics = $main.sampleRate -eq $expectedRate -and $extra.sampleRate -eq $expectedRate -and $main.buffer -eq $expectedBuffer -and $extra.buffer -eq $expectedBuffer -and $main.rateAuto -eq $autoFormat
            monoToFourExplicit = Same-Array $monoRoute.channelMap @(0, 0, 0, 0)
            stereoToFourSilencePadded = Same-Array $stereoRoute.channelMap @(0, 1, -1, -1)
        }) @{ autoFormat = $autoFormat; requestedRate = $main.sampleRate; requestedBuffer = $main.buffer; monoMap = $monoRoute.channelMap; stereoMap = $stereoRoute.channelMap }
    }

    # An ASIO driver owns its hardware callback period. The independent-clock
    # scheduler's 0.5 ms minimum must not reject a valid 192 kHz / 64 ASIO setup.
    $project = New-Project
    $project['asioDrivers'] = @($driverMain)
    $project['sampleRate'] = 192000; $project['bufferSize'] = 64
    $project['rateAuto'] = $false; $project['bufferAuto'] = $false
    Export-Project 'asio-192k-64-samples-valid' $project | Out-Null

    $project = New-Project
    $project['sources'] = @()
    Export-Project 'empty-sources-rejected' $project $false | Out-Null

    # A valid engine config has different routing semantics from a mixer
    # profile. Loading it as a profile must not silently discard its routes.
    $engineProject = [ordered]@{
        version = 3; name = 'Engine configuration, not a mixer profile'
        graphClock = 'independent'; graphSampleRate = 48000; graphBuffer = 256; asio = ''; devices = @()
        sources = @([ordered]@{ id = 'tone'; type = 'test'; channels = @(0, 1); baseFrequency = 1000; level = 0.1 })
        destinations = @([ordered]@{ id = 'sink'; type = 'render'; endpoint = $renderName; channels = @(0, 1) })
        routes = @([ordered]@{ source = 'tone'; destination = 'sink'; gainDb = -12 })
    }
    Export-Project 'engine-config-not-accepted-as-mixer-profile' $engineProject $false | Out-Null

    $project = New-Project
    $project.sources[0]['type'] = 'unsupported-browser-capture'
    Export-Project 'unknown-source-not-replaced-by-test-tone' $project $false | Out-Null
} catch {
    Add-Result 'harness-completion' ([ordered]@{ completed = $false }) @{ error = $_.Exception.Message }
} finally {
    Add-Result 'binaries-unchanged' ([ordered]@{
        mixerUnchanged = $initialMixerHash -eq (Get-FileHash -LiteralPath $MixerExe -Algorithm SHA256).Hash
        routerUnchanged = $initialRouterHash -eq (Get-FileHash -LiteralPath $RouterExe -Algorithm SHA256).Hash
    }) @{ mixerSha256 = $initialMixerHash; routerSha256 = $initialRouterHash }
    $passed = @($cases | Where-Object { -not $_.passed }).Count -eq 0
    Save-Json (Join-Path $OutputDir 'summary.json') ([ordered]@{
        suite = 'mixer-config-offline'; verdict = $(if ($passed) { 'PASS' } else { 'FAIL' })
        mixer = $MixerExe; router = $RouterExe; mixerSha256 = $initialMixerHash; routerSha256 = $initialRouterHash
        audioStreamRequested = $false; routerModes = @('--validate'); cases = @($cases.ToArray())
        evidenceDirectory = $OutputDir
    })
    Write-Host ('Evidence: ' + (Join-Path $OutputDir 'summary.json'))
}
if ($passed) { exit 0 }
exit 1
