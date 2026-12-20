#requires -Version 5.1
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Archive,
    [Parameter(Mandatory)][ValidatePattern('^[A-Fa-f0-9]{64}$')][string]$ExpectedSha256,
    [string]$Destination = 'C:\NLMatrixLab\Applications\20261117-final'
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$system = Get-CimInstance Win32_ComputerSystem
if ($env:COMPUTERNAME -ne 'TESTNLMATRIX' -or $system.Manufacturer -notmatch 'VMware') { throw 'Deployment is confined to the NL VMware guest' }
$target = [IO.Path]::GetFullPath($Destination).TrimEnd('\')
if (-not $target.StartsWith('C:\NLMatrixLab\Applications\', [StringComparison]::OrdinalIgnoreCase)) { throw 'Destination must remain inside the VM application lab' }
if (Test-Path -LiteralPath $target) { throw 'Use a fresh application destination; existing installations are preserved' }
if ((Get-FileHash -LiteralPath $Archive -Algorithm SHA256).Hash -ne $ExpectedSha256) { throw 'Portable archive hash mismatch' }
Expand-Archive -LiteralPath $Archive -DestinationPath $target
$verified = @()
foreach ($line in Get-Content -LiteralPath (Join-Path $target 'SHA256SUMS.txt')) {
    if ($line -notmatch '^([A-Fa-f0-9]{64})  (.+)$') { throw 'Invalid portable manifest entry' }
    $expected = $Matches[1]; $relative = $Matches[2]
    $candidate = [IO.Path]::GetFullPath((Join-Path $target $relative))
    if (-not $candidate.StartsWith($target + '\', [StringComparison]::OrdinalIgnoreCase)) { throw 'Manifest entry leaves application folder' }
    $actual = (Get-FileHash -LiteralPath $candidate -Algorithm SHA256).Hash
    if ($actual -ne $expected) { throw ('Portable file hash mismatch: ' + $relative) }
    $verified += @{file=$relative; sha256=$actual}
}
if (@(Get-ChildItem -LiteralPath $target -File -Recurse | Where-Object Extension -in @('.sys','.inf','.cat','.dll')).Count) { throw 'Unexpected driver or DLL payload in portable' }
$profiles = @()
$focusrite = @(Get-ChildItem 'HKLM:\SOFTWARE\ASIO' -ErrorAction SilentlyContinue | Where-Object PSChildName -eq 'Focusrite USB ASIO')
if ($focusrite.Count -eq 1) {
    $profileDirectory = Join-Path $target 'Profiles VM'
    New-Item -ItemType Directory -Path $profileDirectory | Out-Null
    $mixerExe = Join-Path $target 'Mixer\NL Audio Mixer.exe'
    foreach ($channel in @(0,1)) {
        $name = 'Focusrite Input ' + ($channel + 1) + ' - ritorno diretto'
        $specPath = Join-Path $profileDirectory ($name + '.spec.json')
        $profilePath = Join-Path $profileDirectory ($name + '.json')
        @{
            inputBackend='asio'; inputDevice=$focusrite[0].PSChildName; firstChannel=$channel; channelCount=1
            sendRender='CABLE Input (VB-Audio Virtual Cable)'; sendChannels=2; returnMode='direct'; returnDevice=''
            manualFormat=$false; sampleRate=0; buffer=0; engineMode='balanced'
        } | ConvertTo-Json | Set-Content -LiteralPath $specPath -Encoding utf8
        $arguments = @('--create-remote-profile', $specPath, $profilePath) | ForEach-Object { '"' + $_ + '"' }
        $child = Start-Process -FilePath $mixerExe -ArgumentList $arguments -WindowStyle Hidden -PassThru
        $null = $child.Handle
        try {
            if (-not $child.WaitForExit(10000)) { $child.Kill(); throw 'Profile creation timed out' }
            if ($child.ExitCode -ne 0) { throw 'Profile creation failed' }
        } finally { $child.Dispose() }
        $profile = Get-Content -LiteralPath $profilePath -Raw | ConvertFrom-Json
        if ($profile.engineAutostart) { throw 'VM profile must leave the engine stopped' }
        $profiles += @{file=$profilePath; sha256=(Get-FileHash -LiteralPath $profilePath).Hash; firstChannel1Based=($channel+1)}
    }
    @'
Mixer: Profili > Carica, poi scegli uno dei due file Focusrite Input .json.
Input 1 e Input 2 sono separati: non vengono sommati automaticamente.
Il motore resta fermo fino ad Avvia. Auto segue il formato ASIO attuale;
il collaudo Focusrite e' stato eseguito a 48 kHz / 256 campioni.
Nella piattaforma/Chrome scegli CABLE Output come microfono e Focusrite come
uscita di ascolto. Il ritorno va direttamente alla scheda, senza monitor NL.
La cartella Matrix contiene l'interfaccia originale, con i suoi profili distinti.
Usa un solo engine sullo stesso invio CABLE. Nessun OBS richiesto.
'@ | Set-Content -LiteralPath (Join-Path $target 'AVVIO-VM.txt') -Encoding utf8
}
$shell = New-Object -ComObject WScript.Shell
$desktop = [Environment]::GetFolderPath('Desktop')
$shortcuts = @()
foreach ($entry in @(
    @{name='NL Audio Matrix - sviluppo parallelo'; exe='Matrix\NLMatrixUI.exe'},
    @{name='NL Audio Mixer 0.2.0'; exe='Mixer\NL Audio Mixer.exe'}
)) {
    $linkPath = Join-Path $desktop ($entry.name + '.lnk')
    $link = $shell.CreateShortcut($linkPath)
    $link.TargetPath = Join-Path $target $entry.exe
    $link.WorkingDirectory = Split-Path -Parent $link.TargetPath
    $link.Description = 'Build 17 novembre 2026; stesso router aggiornato, preferenze GUI separate'
    $link.Save()
    $shortcuts += @{path=$linkPath; target=$link.TargetPath}
}
$report = @{verdict='PASS'; computer=$env:COMPUTERNAME; destination=$target; archiveSha256=$ExpectedSha256; verifiedFiles=$verified; shortcuts=$shortcuts; profiles=$profiles; driverInstallation=$false; existingApplicationsChanged=$false; audioDefaultsChanged=$false}
$report | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath (Join-Path $target 'DEPLOYMENT.json') -Encoding utf8
Write-Output ('PASS: ' + $target + '; verified files: ' + $verified.Count)
