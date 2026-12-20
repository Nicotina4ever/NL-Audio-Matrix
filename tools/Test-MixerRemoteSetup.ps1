#requires -Version 5.1
<#
.SYNOPSIS
    Verifies the real remote-session profile builder and router export offline.
.DESCRIPTION
    Calls Mixer --create-remote-profile, then --export-engine-config, then router
    --validate. Uses unique nonexistent device names; no stream or GUI session is
    requested. Profile specs, exports, logs and summary stay in OutputDir.
    Requires a Mixer build implementing --create-remote-profile.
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
if (-not $OutputDir) { $OutputDir = Join-Path $workspace ('reports\mixer-remote-setup\' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff')) }
$OutputDir = [IO.Path]::GetFullPath($OutputDir)
New-Item -ItemType Directory -Path $OutputDir -Force | Out-Null
$utf8 = New-Object Text.UTF8Encoding($false)
$results = New-Object 'System.Collections.Generic.List[object]'
$token = [guid]::NewGuid().ToString('N')
$inputName = '__NL_REMOTE_INPUT_' + $token
$sendName = '__NL_REMOTE_SEND_' + $token
$returnName = '__NL_REMOTE_RETURN_' + $token
$mixerHash = (Get-FileHash -LiteralPath $MixerExe -Algorithm SHA256).Hash
$routerHash = (Get-FileHash -LiteralPath $RouterExe -Algorithm SHA256).Hash

function Save-Json([string]$Path, $Object) {
    [IO.File]::WriteAllText($Path, ($Object | ConvertTo-Json -Depth 16), $utf8)
}
function Record-Result([string]$Name, $Checks, $Evidence) {
    $passed = @($Checks.Values | Where-Object { -not $_ }).Count -eq 0
    $results.Add([ordered]@{ name = $Name; passed = $passed; checks = $Checks; evidence = $Evidence })
    Write-Host ($Name + ': ' + $(if ($passed) { 'PASS' } else { 'FAIL' }))
}
function Same-Array($Actual, $Expected) { return (@($Actual) -join ',') -eq (@($Expected) -join ',') }
function Run-Owned([string]$Name, [string]$Exe, [string[]]$Arguments) {
    $quoted = @($Arguments | ForEach-Object { '"' + $_ + '"' })
    $watch = [Diagnostics.Stopwatch]::StartNew()
    $child = Start-Process -FilePath $Exe -ArgumentList $quoted -WindowStyle Hidden -PassThru `
        -RedirectStandardOutput (Join-Path $OutputDir ($Name + '.stdout.log')) `
        -RedirectStandardError (Join-Path $OutputDir ($Name + '.stderr.log'))
    $timedOut = $false
    try {
        if (-not $child.WaitForExit(10000)) {
            $timedOut = $true
            $child.Kill()
            if (-not $child.WaitForExit(5000)) { throw "Owned child '$Name' did not stop" }
        }
        $child.Refresh()
        $code = $child.ExitCode
    } finally {
        $watch.Stop()
        $child.Dispose()
    }
    return [pscustomobject]@{ exitCode = $code; timedOut = $timedOut; elapsedSeconds = $watch.Elapsed.TotalSeconds }
}
function New-Spec([string]$Backend, [string]$ReturnMode) {
    return [ordered]@{
        name = 'NL remote setup offline proof'; inputBackend = $Backend; inputDevice = $inputName
        firstChannel = 1; channelCount = 1; sendRender = $sendName; sendChannels = 2
        returnMode = $ReturnMode; returnDevice = $(if ($ReturnMode -eq 'process') { '__NL_REMOTE_PROCESS_' + $token + '.exe' } elseif ($ReturnMode -eq 'capture') { $returnName } else { '' })
        sampleRate = 0; buffer = 0; manualFormat = $false; engineMode = 'balanced'
    }
}
function Check-Profile([string]$Name, $Spec) {
    $specPath = Join-Path $OutputDir ($Name + '.spec.json')
    $profilePath = Join-Path $OutputDir ($Name + '.profile.json')
    $configPath = Join-Path $OutputDir ($Name + '.router.json')
    Save-Json $specPath $Spec
    $create = Run-Owned ($Name + '-create') $MixerExe @('--create-remote-profile', $specPath, $profilePath)
    $checks = [ordered]@{
        builderSucceeded = $create.exitCode -eq 0; builderBounded = -not $create.timedOut
        profileWritten = Test-Path -LiteralPath $profilePath
    }
    $evidence = [ordered]@{ builderExit = $create.exitCode; specPath = $specPath; profilePath = $profilePath }
    if ($checks['profileWritten']) {
        $profile = Get-Content -LiteralPath $profilePath -Raw | ConvertFrom-Json
        $export = Run-Owned ($Name + '-export') $MixerExe @('--export-engine-config', $profilePath, $configPath)
        $checks['exportSucceeded'] = $export.exitCode -eq 0 -and -not $export.timedOut
        $checks['configWritten'] = Test-Path -LiteralPath $configPath
        if ($checks['configWritten']) {
            $config = Get-Content -LiteralPath $configPath -Raw | ConvertFrom-Json
            $validate = Run-Owned ($Name + '-validate') $RouterExe @('--config', $configPath, '--validate')
            $checks['routerAcceptsActualExport'] = $validate.exitCode -eq 0 -and -not $validate.timedOut
            $evidence['validatorExit'] = $validate.exitCode
            $evidence['configPath'] = $configPath
            $localSources = @($profile.sources | Where-Object {
                ($Spec.inputBackend -eq 'asio' -and $_.type -eq 'asio') -or
                ($Spec.inputBackend -eq 'capture' -and $_.type -eq 'capture' -and $_.endpoint -eq $Spec.inputDevice)
            })
            $sendDestinations = @($profile.destinations | Where-Object { $_.role -eq 'send' })
            $checks['oneSelectedInput'] = $localSources.Count -eq 1
            $checks['oneExplicitSend'] = $sendDestinations.Count -eq 1 -and @($profile.destinations).Count -eq 1
            $checks['noSoftwareMonitor'] = @($profile.destinations | Where-Object { $_.role -eq 'monitor' }).Count -eq 0
            $checks['noAsioOutput'] = @($config.destinations | Where-Object { $_.type -eq 'asio-out' }).Count -eq 0
            if ($localSources.Count -eq 1) {
                $local = $localSources[0]
                $checks['inputSelectionPreserved'] = $local.firstChannel -eq $Spec.firstChannel -and $local.numChannels -eq $Spec.channelCount
                $engineLocal = @($config.sources | Where-Object { $_.id -eq $local.id })
                $expectedChannels = @($Spec.firstChannel..($Spec.firstChannel + $Spec.channelCount - 1))
                $checks['engineInputChannelsPreserved'] = $engineLocal.Count -eq 1 -and (Same-Array $engineLocal[0].channels $expectedChannels)
                if ($sendDestinations.Count -eq 1) {
                    $send = $sendDestinations[0]
                    $checks['sendSelectionPreserved'] = $send.type -eq 'render' -and $send.endpoint -eq $Spec.sendRender -and $send.numChannels -eq $Spec.sendChannels
                    $localRoutes = @($config.routes | Where-Object { $_.source -eq $local.id -and $_.destination -eq $send.id })
                    $checks['localReachesSend'] = $localRoutes.Count -eq 1
                }
            }
            if ($Spec.inputBackend -eq 'capture') {
                $checks['windowsUsesIndependentClock'] = $profile.independentClock -and @($profile.asioDrivers).Count -eq 0 -and $config.graphClock -eq 'independent' -and $config.asio -eq ''
                $checks['windowsAutoFormatPreserved'] = $profile.rateAuto -and $profile.bufferAuto
            } else {
                $checks['asioDevicePreserved'] = @($profile.asioDrivers).Count -eq 1 -and $profile.asioDrivers[0] -eq $Spec.inputDevice -and $config.asio -eq $Spec.inputDevice -and $config.graphClock -eq 'asio'
                $mainDevices = @($config.devices | Where-Object { $_.id -eq 'main' })
                $checks['asioFormatChoicePreserved'] = $mainDevices.Count -eq 1
                if ($mainDevices.Count -eq 1) {
                    $expectedRate = if ($Spec.manualFormat) { $Spec.sampleRate } else { 0 }
                    $expectedBuffer = if ($Spec.manualFormat) { $Spec.buffer } else { 0 }
                    $checks['asioFormatChoicePreserved'] = $mainDevices[0].sampleRate -eq $expectedRate -and $mainDevices[0].buffer -eq $expectedBuffer -and $mainDevices[0].rateAuto -eq (-not $Spec.manualFormat)
                }
            }
            $returnSources = @($profile.sources | Where-Object {
                ($Spec.returnMode -eq 'process' -and $_.type -eq 'process' -and $_.process -eq $Spec.returnDevice) -or
                ($Spec.returnMode -eq 'capture' -and $_.type -eq 'capture' -and $_.endpoint -eq $Spec.returnDevice)
            })
            if ($Spec.returnMode -eq 'direct') {
                $checks['directReturnNeedsNoSoftwareSource'] = @($profile.sources).Count -eq 1 -and $returnSources.Count -eq 0
            } else {
                $checks['explicitReturnSource'] = @($profile.sources).Count -eq 2 -and $returnSources.Count -eq 1
                if ($returnSources.Count -eq 1) {
                    $return = $returnSources[0]
                    $checks['returnExcludedFromEverySend'] = @($sendDestinations | Where-Object { @($_.exclude) -notcontains $return.id }).Count -eq 0
                    $engineSends = @($config.destinations | Where-Object { $sendDestinations.id -contains $_.id })
                    $checks['engineMixMinusPreserved'] = $engineSends.Count -eq $sendDestinations.Count -and @($engineSends | Where-Object { @($_.mixMinus) -notcontains $return.id }).Count -eq 0
                    $checks['noReturnRouteToSend'] = @($config.routes | Where-Object { $_.source -eq $return.id -and $sendDestinations.id -contains $_.destination }).Count -eq 0
                }
            }
            $evidence['sources'] = @($profile.sources).Count
            $evidence['destinations'] = @($profile.destinations).Count
            $evidence['clock'] = $config.graphClock
        }
    }
    Record-Result $Name $checks $evidence
}

try {
    Check-Profile 'asio-input2-direct-auto' (New-Spec 'asio' 'direct')
    $spec = New-Spec 'asio' 'direct'
    $spec['manualFormat'] = $true; $spec['sampleRate'] = 96000; $spec['buffer'] = 128
    Check-Profile 'asio-input2-direct-manual-96k-128' $spec
    Check-Profile 'windows-input2-direct-auto' (New-Spec 'capture' 'direct')
    Check-Profile 'windows-input2-process-mix-minus' (New-Spec 'capture' 'process')
    Check-Profile 'windows-input2-capture-mix-minus' (New-Spec 'capture' 'capture')
    $spec = New-Spec 'capture' 'capture'
    $spec['firstChannel'] = 2; $spec['channelCount'] = 4; $spec['sendChannels'] = 4
    Check-Profile 'windows-four-channel-selection' $spec

    $invalidSpecs = @(
        @{ name = 'empty-input'; key = 'inputDevice'; value = '' },
        @{ name = 'empty-send'; key = 'sendRender'; value = '' },
        @{ name = 'invalid-return'; key = 'returnMode'; value = 'implicit' },
        @{ name = 'negative-first-channel'; key = 'firstChannel'; value = -1 },
        @{ name = 'empty-process-return'; key = 'returnDevice'; value = ''; mode = 'process' },
        @{ name = 'empty-capture-return'; key = 'returnDevice'; value = ''; mode = 'capture' }
    )
    foreach ($invalid in $invalidSpecs) {
        $mode = if ($invalid.ContainsKey('mode')) { $invalid.mode } else { 'direct' }
        $spec = New-Spec 'capture' $mode
        $spec[$invalid.key] = $invalid.value
        $specPath = Join-Path $OutputDir ($invalid.name + '.spec.json')
        $profilePath = Join-Path $OutputDir ($invalid.name + '.profile.json')
        Save-Json $specPath $spec
        $run = Run-Owned ($invalid.name + '-create') $MixerExe @('--create-remote-profile', $specPath, $profilePath)
        Record-Result $invalid.name ([ordered]@{
            rejectedWithExit2 = $run.exitCode -eq 2; boundedExit = -not $run.timedOut
            noInvalidProfile = -not (Test-Path -LiteralPath $profilePath)
        }) @{ exitCode = $run.exitCode; elapsedSeconds = $run.elapsedSeconds }
    }
} catch {
    Record-Result 'harness-completion' ([ordered]@{ completed = $false }) @{ error = $_.Exception.Message }
} finally {
    Record-Result 'binaries-unchanged' ([ordered]@{
        mixerUnchanged = $mixerHash -eq (Get-FileHash -LiteralPath $MixerExe -Algorithm SHA256).Hash
        routerUnchanged = $routerHash -eq (Get-FileHash -LiteralPath $RouterExe -Algorithm SHA256).Hash
    }) @{ mixerSha256 = $mixerHash; routerSha256 = $routerHash }
    $passed = @($results | Where-Object { -not $_.passed }).Count -eq 0
    Save-Json (Join-Path $OutputDir 'summary.json') ([ordered]@{
        suite = 'mixer-remote-setup-offline'; verdict = $(if ($passed) { 'PASS' } else { 'FAIL' })
        mixerSha256 = $mixerHash; routerSha256 = $routerHash; audioStreamsRequested = $false
        routerMode = '--validate'; cases = @($results.ToArray()); evidenceDirectory = $OutputDir
    })
    Write-Host ('Evidence: ' + (Join-Path $OutputDir 'summary.json'))
}
if ($passed) { exit 0 }
exit 1
