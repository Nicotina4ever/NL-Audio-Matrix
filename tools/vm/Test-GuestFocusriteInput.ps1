#requires -Version 5.1
[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$RouterExe,[Parameter(Mandatory=$true)][string]$OutputDirectory,[string]$DriverName='Focusrite USB ASIO')
$ErrorActionPreference='Stop'
$system=Get-CimInstance Win32_ComputerSystem
if($env:COMPUTERNAME -ne 'TESTNLMATRIX' -or $system.Manufacturer -notmatch 'VMware'){throw 'Guest-only check'}
New-Item -ItemType Directory -Path $OutputDirectory -Force|Out-Null
$configPath=Join-Path $OutputDirectory 'input-only.json'
$metersPath=Join-Path $OutputDirectory 'meters.jsonl'
@{version=3;asio=$DriverName;devices=@(@{id='main';backend='asio';driver=$DriverName;clockMaster=$true;sampleRate=0;buffer=0;rateAuto=$true})
sources=@(@{id='input1';type='asio-in';deviceId='main';channels=@(0)},@{id='input2';type='asio-in';deviceId='main';channels=@(1)})
destinations=@(@{id='null';type='null';channels=@(0,1)})
routes=@(@{source='input1';destination='null';channelMap=@(0,-1)},@{source='input2';destination='null';channelMap=@(-1,0)})}|ConvertTo-Json -Depth 9|Set-Content -LiteralPath $configPath -Encoding utf8
$argsText='--config "'+$configPath+'" --seconds 5 --telemetry "'+$metersPath+'"'
$p=Start-Process -FilePath $RouterExe -ArgumentList $argsText -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $OutputDirectory 'stdout.log') -RedirectStandardError (Join-Path $OutputDirectory 'stderr.log')
$null=$p.Handle
$timeout=$false
try{if(-not $p.WaitForExit(20000)){$timeout=$true;$p.Kill();$p.WaitForExit(5000)|Out-Null};$exitCode=$p.ExitCode}finally{$p.Dispose()}
$meters=@();if(Test-Path -LiteralPath $metersPath){$meters=@(Get-Content -LiteralPath $metersPath|Where-Object{$_.StartsWith('METERS ')}|ForEach-Object{$_.Substring(7)|ConvertFrom-Json})}
$last=if($meters.Count){$meters[-1]}else{$null}
$openedOutputs=if($last){($last.devices|Measure-Object outputs -Sum).Sum}else{$null}
$pass=$exitCode -eq 0 -and -not $timeout -and $last -and $last.engineHealthy -and -not $last.asioError -and $openedOutputs -eq 0 -and $last.framesProcessed -gt 100000
$result=@{pass=$pass;exitCode=$exitCode;timedOut=$timeout;computer=$env:COMPUTERNAME;requestedRate='Auto';requestedBuffer='Auto';outputsOpened=$openedOutputs;audioSaved=$false;finalTelemetry=$last;scope='Guest ASIO input open/callbacks only; distinct hardware signals and physical output continuity not proved'}
$result|ConvertTo-Json -Depth 14|Set-Content -LiteralPath (Join-Path $OutputDirectory 'summary.json') -Encoding utf8
Write-Output ('Focusrite input-only: '+$(if($pass){'PASS'}else{'FAIL'}))
if(-not $pass){Get-Content -LiteralPath (Join-Path $OutputDirectory 'stderr.log');exit 1}
