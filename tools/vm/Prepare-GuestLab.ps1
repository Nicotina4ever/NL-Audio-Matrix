#requires -Version 5.1
[CmdletBinding()]
param([string]$LabDirectory='C:\NLMatrixLab\20261117')
$ErrorActionPreference='Stop'
$system=Get-CimInstance Win32_ComputerSystem
if($env:COMPUTERNAME -ne 'TESTNLMATRIX' -or $system.Manufacturer -notmatch 'VMware') { throw 'This script is restricted to the NL VMware guest' }
New-Item -ItemType Directory -Path $LabDirectory -Force|Out-Null
# The user explicitly authorized this VM as a playground. Only guest processes
# are stopped; the host's Chrome, REAPER and audio drivers are out of scope.
$stopped=@()
foreach($name in @('chrome','NLMatrixRouter','NLMatrixUI','NL Audio Mixer','VBAudioMatrix','VBAudioMatrix_x64')){
    foreach($process in @(Get-Process -Name $name -ErrorAction SilentlyContinue)){
        $stopped+=@{name=$process.ProcessName;id=$process.Id}
        Stop-Process -Id $process.Id -Force
    }
}
$manifest=[ordered]@{computer=$env:COMPUTERNAME;manufacturer=$system.Manufacturer;lab=$LabDirectory;stoppedGuestProcesses=$stopped;hostChanges=$false;driverChanges=$false}
$manifest|ConvertTo-Json -Depth 6|Set-Content -LiteralPath (Join-Path $LabDirectory 'lab-preparation.json') -Encoding utf8
Write-Output "Guest lab ready: $LabDirectory"
