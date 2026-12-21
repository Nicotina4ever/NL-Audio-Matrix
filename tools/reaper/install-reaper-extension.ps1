$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$script = Join-Path $here 'NL_Audio_Matrix_ReaRoute.lua'
$presets = Join-Path $here 'Presets'
$reaperScripts = Join-Path $env:APPDATA 'REAPER\Scripts\NL Audio Matrix'
New-Item -ItemType Directory -Force -Path $reaperScripts | Out-Null
Copy-Item -LiteralPath $script -Destination (Join-Path $reaperScripts 'NL_Audio_Matrix_ReaRoute.lua') -Force
Write-Host ('ReaScript installato in: ' + $reaperScripts)
$targets = @()
if (Test-Path 'C:\NLMatrix\Presets') { $targets += 'C:\NLMatrix\Presets' }
if (Test-Path 'C:\NLMatrix\Mixer\Presets') { $targets += 'C:\NLMatrix\Mixer\Presets' }
$releaseRoot = Split-Path -Parent $here
$matrixPresets = Join-Path $releaseRoot 'Matrix\Presets'
$mixerPresets = Join-Path $releaseRoot 'Mixer\Presets'
if (Test-Path $matrixPresets) { $targets += $matrixPresets }
if (Test-Path $mixerPresets) { $targets += $mixerPresets }
foreach ($t in ($targets | Select-Object -Unique)) {
  $presetName = if ($t -match '\\Mixer(\\|$)') { 'rearoute_4ch_mixer.json' } else { 'rearoute_4ch_matrix.json' }
  Copy-Item -LiteralPath (Join-Path $presets $presetName) -Destination (Join-Path $t $presetName) -Force
  Write-Host ('Preset ReaRoute copiato in: ' + $t + ' (' + $presetName + ')')
}
$found = $false
foreach ($k in @('HKLM:\SOFTWARE\ASIO\ReaRoute ASIO (x64)','HKLM:\SOFTWARE\WOW6432Node\ASIO\ReaRoute ASIO (x64)','HKLM:\SOFTWARE\ASIO\ReaRoute ASIO','HKLM:\SOFTWARE\WOW6432Node\ASIO\ReaRoute ASIO')) {
  if (Test-Path $k) { $found = $true }
}
if (-not $found) {
  Write-Host 'ATTENZIONE: ReaRoute ASIO non risulta installato. Reinstalla REAPER includendo il componente ReaRoute.' -ForegroundColor Yellow
} else {
  Write-Host 'ReaRoute ASIO rilevato nel sistema.'
}
Write-Host ''
Write-Host 'In REAPER: Actions > Show action list > New action > Load ReaScript...'
Write-Host ('Seleziona: ' + (Join-Path $reaperScripts 'NL_Audio_Matrix_ReaRoute.lua'))
Write-Host 'Poi esegui l''azione per creare le 4 tracce NL Matrix (input ReaRoute 1..4).'
Write-Host 'Carica il preset rearoute_4ch_matrix.json (Matrix) o rearoute_4ch_mixer.json (Mixer).'
