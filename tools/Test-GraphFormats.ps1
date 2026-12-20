#requires -Version 5.1
[CmdletBinding()]
param([double[]]$SampleRates=@(44100,48000,96000),[int[]]$Buffers=@(64,128,256,512),[string]$OutputDir='')
$ErrorActionPreference='Stop'
$workspace=Split-Path -Parent $PSScriptRoot
$router=Join-Path $workspace 'app\build\NLMatrixRouter_artefacts\Release\NLMatrixRouter.exe'
if (-not $OutputDir) {$OutputDir=Join-Path $workspace ('reports\graph-formats\'+(Get-Date -Format 'yyyyMMdd-HHmmss-fff'))}
New-Item -ItemType Directory -Path $OutputDir -Force | Out-Null
$cases=@()
foreach($rate in $SampleRates) { foreach($buffer in $Buffers) {
    $name="rate-$rate-buffer-$buffer"
    $cfgPath=Join-Path $OutputDir "$name.json"
    $meterPath=Join-Path $OutputDir "$name.meters.jsonl"
    $config=@{version=3;graphClock='independent';graphSampleRate=$rate;graphBuffer=$buffer
        sources=@(@{id='tone';type='test';channels=@(0);baseFrequency=997;level=0.2})
        destinations=@(@{id='sink';type='null';channels=@(0)})
        routes=@(@{source='tone';destination='sink'})}
    $config | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $cfgPath -Encoding utf8
    $argsText='--config "'+$cfgPath+'" --seconds 2 --telemetry "'+$meterPath+'"'
    $p=Start-Process -FilePath $router -ArgumentList $argsText -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $OutputDir "$name.stdout.log") -RedirectStandardError (Join-Path $OutputDir "$name.stderr.log")
    $timeout=$false
    try {if(-not $p.WaitForExit(10000)){$timeout=$true;$p.Kill();$p.WaitForExit(5000)|Out-Null};$p.Refresh();$code=$p.ExitCode}finally{$p.Dispose()}
    $meters=@()
    if(Test-Path -LiteralPath $meterPath){$meters=@(Get-Content -LiteralPath $meterPath|Where-Object{$_.StartsWith('METERS ')}|ForEach-Object{$_.Substring(7)|ConvertFrom-Json})}
    $last=if($meters.Count){$meters[-1]}else{$null}
    $sink=if($last){@($last.nodes|Where-Object id -eq 'sink')}else{@()}
    $checks=[ordered]@{normalExit=$code -eq 0 -and -not $timeout;telemetry=$null -ne $last;format=$last -and $last.engineRate -eq $rate -and $last.engineBuffer -eq $buffer
        healthy=$last -and $last.engineHealthy -and -not $last.asioError
        clockFollowsTime=$last -and [math]::Abs($last.framesProcessed-$last.expectedFrames) -lt ($rate*0.05)
        signal=$sink.Count -eq 1 -and $sink[0].channels[0] -gt 0.19 -and $sink[0].channels[0] -lt 0.21}
    $passed=@($checks.Values|Where-Object{-not $_}).Count -eq 0
    $case=[ordered]@{sampleRate=$rate;bufferSamples=$buffer;blockMs=$buffer*1000/$rate;passed=$passed;timingVerdict=$(if($last.schedulerMissedPeriods -gt 0){'WARN'}else{'PASS'});checks=$checks;missedPeriods=$last.schedulerMissedPeriods;frames=$last.framesProcessed;expectedFrames=$last.expectedFrames}
    $cases+=$case
    Write-Host "$name : $(if($passed){'PASS'}else{'FAIL'}), scheduler missed=$($case.missedPeriods)"
}}
$passed=@($cases|Where-Object{-not $_.passed}).Count -eq 0
$timingWarn=@($cases|Where-Object timingVerdict -eq 'WARN').Count
@{verdict=$(if(-not $passed){'FAIL'}elseif($timingWarn){'PASS_WITH_TIMING_WARNINGS'}else{'PASS'});timingWarningCases=$timingWarn;routerSha256=(Get-FileHash -LiteralPath $router).Hash;cases=$cases;hardwareOpened=$false;scope='Independent graph format and pacing only, not ASIO hardware formats or end-to-end latency. Missed deadlines are timing warnings, not a dropout-free PASS.'}|ConvertTo-Json -Depth 10|Set-Content -LiteralPath (Join-Path $OutputDir 'summary.json') -Encoding utf8
Write-Host "Evidence: $OutputDir"
if(-not $passed){exit 1}
