#requires -Version 5.1
[CmdletBinding()]
param(
    [ValidateSet('asio','capture')][string]$Backend = 'asio',
    [Parameter(Mandatory=$true)][string]$InputDevice,
    [ValidatePattern('^\d+(,\d+)*$')][string]$Channels = '0',
    [ValidateRange(3,15)][int]$Seconds = 5,
    [string]$OutputDir = ''
)
$ErrorActionPreference = 'Stop'
$workspace = Split-Path -Parent $PSScriptRoot
$router = Join-Path $workspace 'app\build\NLMatrixRouter_artefacts\Release\NLMatrixRouter.exe'
$selectedChannels=@($Channels.Split(',') | ForEach-Object { [int]$_ })
if (-not $OutputDir) { $OutputDir = Join-Path $workspace ('reports\capture-readonly\' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff')) }
New-Item -ItemType Directory -Path $OutputDir -Force | Out-Null
$config = [ordered]@{
    version=3; name='NL input-only hardware check'; graphClock='independent'; graphSampleRate=48000; graphBuffer=256
    sources=@(@{id='input';type='capture';endpoint=$InputDevice;channels=$selectedChannels})
    destinations=@(@{id='meter-only';type='null';channels=@(0..($selectedChannels.Count-1))})
    routes=@(@{source='input';destination='meter-only'})
}
if ($Backend -eq 'asio') {
    $config.graphClock='asio'
    $config['asio']=$InputDevice
    $config['devices']=@(@{id='main';backend='asio';driver=$InputDevice;sampleRate=0;buffer=0;rateAuto=$true;clockMaster=$true})
    $config.sources=@(@{id='input';type='asio-in';deviceId='main';channels=$selectedChannels})
}
$configPath=Join-Path $OutputDir 'config.json'
$telemetryPath=Join-Path $OutputDir 'meters.jsonl'
$stdout=Join-Path $OutputDir 'stdout.log'
$stderr=Join-Path $OutputDir 'stderr.log'
$config | ConvertTo-Json -Depth 9 | Set-Content -LiteralPath $configPath -Encoding utf8
$beforeReaper=@(Get-Process -Name reaper -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Id)
$argsText='--config "' + $configPath + '" --seconds ' + $Seconds + ' --telemetry "' + $telemetryPath + '"'
$p=Start-Process -FilePath $router -ArgumentList $argsText -WindowStyle Hidden -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr
$timedOut=$false
try {
    if (-not $p.WaitForExit(($Seconds+10)*1000)) { $timedOut=$true; $p.Kill(); $p.WaitForExit(5000) | Out-Null }
    $p.Refresh(); $code=$p.ExitCode
} finally { $p.Dispose() }
$meters=@()
if (Test-Path -LiteralPath $telemetryPath) {
    $meters=@(Get-Content -LiteralPath $telemetryPath | Where-Object { $_.StartsWith('METERS ') } | ForEach-Object { $_.Substring(7) | ConvertFrom-Json })
}
$last=if ($meters.Count) { $meters[-1] } else { $null }
$nodes=if ($last) { @($last.nodes | Where-Object id -eq 'input') } else { @() }
$afterReaper=@(Get-Process -Name reaper -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Id)
$reaperUnchanged=(@($beforeReaper | Where-Object { $_ -notin $afterReaper }).Count -eq 0)
$openedOutputs=if ($last -and $Backend -eq 'asio') { @($last.devices | ForEach-Object outputs | Measure-Object -Sum)[0].Sum } else { 0 }
$healthy=@($meters | Where-Object { $_.uptimeS -ge 1 -and (-not $_.engineHealthy -or $_.asioError) }).Count -eq 0
$steady=@($meters|Where-Object {$_.uptimeS -ge 1})
$firstNode=if($steady.Count){@($steady[0].nodes|Where-Object id -eq 'input')[0]}else{$null}
$steadyUnderruns=if($firstNode -and $nodes.Count){$nodes[0].underruns-$firstNode.underruns}else{$null}
$steadyDropped=if($firstNode -and $nodes.Count){$nodes[0].dropped-$firstNode.dropped}else{$null}
$passed=$code -eq 0 -and -not $timedOut -and $last -and $last.framesProcessed -gt 0 -and $nodes.Count -eq 1 -and $nodes[0].online -and $openedOutputs -eq 0 -and $reaperUnchanged -and $healthy -and $steady.Count -ge 2 -and $steadyUnderruns -eq 0 -and $steadyDropped -eq 0
$result=[ordered]@{
    verdict=$(if($passed){'PASS'}else{'FAIL'});backend=$Backend;inputDevice=$InputDevice;exitCode=$code;timedOut=$timedOut
    audioSaved=$false;physicalOutputRequested=$false;virtualOutputRequested=$false;openedAsioOutputs=$openedOutputs
    reaperBefore=$beforeReaper;reaperAfter=$afterReaper;reaperProcessStillRunning=$reaperUnchanged
    requestedSampleRate=$(if($Backend -eq 'asio'){'Auto'}else{'graph 48000'});requestedBuffer=$(if($Backend -eq 'asio'){'Auto'}else{'graph 256'})
    warmupSeconds=1;steadyUnderruns=$steadyUnderruns;steadyDropped=$steadyDropped;startupUnderruns=$(if($firstNode){$firstNode.underruns}else{$null})
    finalTelemetry=$last;routerSha256=(Get-FileHash -LiteralPath $router).Hash
    limitations='Input open/callbacks/meters only; process survival does not prove uninterrupted REAPER audio, channel identity or full end-to-end continuity.'
}
$result | ConvertTo-Json -Depth 14 | Set-Content -LiteralPath (Join-Path $OutputDir 'summary.json') -Encoding utf8
[pscustomobject]@{verdict=$result.verdict;backend=$Backend;exitCode=$code;outputs=$openedOutputs;rate=$last.engineRate;buffer=$last.engineBuffer;frames=$last.framesProcessed;summary=(Join-Path $OutputDir 'summary.json')}
if (-not $passed) { Get-Content -LiteralPath $stderr; exit 1 }
