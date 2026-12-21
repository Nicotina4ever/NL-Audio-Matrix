param(
    [switch]$DryRun,
    [switch]$SkipCable,
    [switch]$SkipMatrix,
    [switch]$NoRebootPrompt,
    [switch]$Force,
    [string]$CableUrl = 'https://download.vb-audio.com/Download_CABLE/VBCABLE_Driver_Pack46.zip',
    [string]$MatrixUrl = 'https://download.vb-audio.com/Download_Mixer/VBAudioMatrix_Setup_v2030.zip'
)
$ErrorActionPreference = 'Stop'
$script:Title = 'NL Audio Matrix - VB-Audio setup'
$script:DataDir = Join-Path $env:LOCALAPPDATA 'NL Audio Matrix\VBMatrix'
$script:LogPath = Join-Path $script:DataDir 'vb-setup.log'
$script:DownloadDir = Join-Path $env:TEMP 'NLMatrix-VBSetup'
function Ensure-DataDir { if (-not (Test-Path -LiteralPath $script:DataDir)) { New-Item -ItemType Directory -Force -Path $script:DataDir | Out-Null } }
function Write-Log([string]$m) { try { Ensure-DataDir; Add-Content -LiteralPath $script:LogPath -Value ((Get-Date -Format 'yyyy-MM-dd HH:mm:ss') + ' ' + $m) -Encoding UTF8 } catch {} }
function Show-Box([string]$Text, [string]$Icon = 'Information', [string]$Buttons = 'OK') {
    Add-Type -AssemblyName System.Windows.Forms
    $i = [System.Windows.Forms.MessageBoxIcon]::Information
    if ($Icon -eq 'Error') { $i = [System.Windows.Forms.MessageBoxIcon]::Error }
    elseif ($Icon -eq 'Warning') { $i = [System.Windows.Forms.MessageBoxIcon]::Warning }
    $b = [System.Windows.Forms.MessageBoxButtons]::OK
    if ($Buttons -eq 'YesNo') { $b = [System.Windows.Forms.MessageBoxButtons]::YesNo }
    return [System.Windows.Forms.MessageBox]::Show($Text, $script:Title, $b, $i)
}
function Test-Admin {
    $id = [Security.Principal.WindowsIdentity]::GetCurrent()
    $p = New-Object Security.Principal.WindowsPrincipal($id)
    return $p.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
}
function Test-VbCable {
    try {
        $ep = Get-PnpDevice -Class AudioEndpoint -ErrorAction SilentlyContinue | Where-Object { $_.FriendlyName -match '^CABLE (Input|Output)' }
        if ($ep) { return $true }
    } catch {}
    return (Test-Path -LiteralPath 'C:\Program Files\VB\CABLE\VBCABLE_Setup_x64.exe')
}
function Test-VbMatrixCoconut {
    return (Test-Path -LiteralPath 'C:\Program Files (x86)\VB\VBAudioMatrix\VBAudioMatrixCoconut_x64.exe') -or (Test-Path -LiteralPath 'C:\Program Files\VB\VBAudioMatrix\VBAudioMatrixCoconut_x64.exe')
}
function Test-VbMatrixStandard {
    return (Test-Path -LiteralPath 'C:\Program Files (x86)\VB\VBAudioMatrix\VBAudioMatrix_x64.exe') -or (Test-Path -LiteralPath 'C:\Program Files\VB\VBAudioMatrix\VBAudioMatrix_x64.exe')
}
function Get-SetupFromZip([string]$ZipPath, [string]$ExtractDir, [string]$SetupName) {
    if (Test-Path -LiteralPath $ExtractDir) { Remove-Item -LiteralPath $ExtractDir -Recurse -Force -ErrorAction SilentlyContinue }
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [System.IO.Compression.ZipFile]::ExtractToDirectory($ZipPath, $ExtractDir)
    $exe = Join-Path $ExtractDir $SetupName
    if (-not (Test-Path -LiteralPath $exe)) { throw ('Setup non trovato nel pacchetto: ' + $SetupName) }
    $sig = Get-AuthenticodeSignature -LiteralPath $exe
    $subject = ''
    if ($sig.SignerCertificate) { $subject = $sig.SignerCertificate.Subject }
    if ($sig.Status -ne 'Valid' -or $subject -notmatch 'BUREL VINCENT|Vincent Burel') {
        throw ('Firma Authenticode non valida per ' + $SetupName + ' (stato=' + $sig.Status + ')')
    }
    Write-Log ('verified ' + $exe + ' signer=' + $subject)
    return $exe
}
function Get-OfficialSetup([string]$Url, [string]$ZipName, [string]$ExtractName, [string]$SetupName) {
    if (-not (Test-Path -LiteralPath $script:DownloadDir)) { New-Item -ItemType Directory -Force -Path $script:DownloadDir | Out-Null }
    $zip = Join-Path $script:DownloadDir $ZipName
    if (-not (Test-Path -LiteralPath $zip)) {
        Write-Log ('download ' + $Url)
        Invoke-WebRequest -Uri $Url -OutFile $zip -UseBasicParsing
    }
    $extract = Join-Path $script:DownloadDir $ExtractName
    return Get-SetupFromZip $zip $extract $SetupName
}
function Install-Official([string]$SetupPath, [string]$Arguments, [string]$Label) {
    Write-Log ('run ' + $Label + ' ' + $SetupPath + ' ' + $Arguments)
    if ($DryRun) { Write-Host ('DRYRUN would run: ' + $SetupPath + ' ' + $Arguments); return 0 }
    $p = Start-Process -FilePath $SetupPath -ArgumentList $Arguments -Wait -PassThru
    Write-Log ($Label + ' exit=' + $p.ExitCode)
    return $p.ExitCode
}
try {
    Ensure-DataDir
    if (-not $DryRun -and -not (Test-Admin)) {
        $argLine = '-NoProfile -ExecutionPolicy Bypass -File "' + $PSCommandPath + '"'
        if ($SkipCable) { $argLine += ' -SkipCable' }
        if ($SkipMatrix) { $argLine += ' -SkipMatrix' }
        if ($NoRebootPrompt) { $argLine += ' -NoRebootPrompt' }
        if ($Force) { $argLine += ' -Force' }
        Start-Process -FilePath 'powershell.exe' -Verb RunAs -ArgumentList $argLine | Out-Null
        exit 0
    }
    $cable = Test-VbCable
    $matrixCoconut = Test-VbMatrixCoconut
    $matrixStandard = Test-VbMatrixStandard
    Write-Output ('VB-Cable installed: ' + $cable)
    Write-Output ('VB-Matrix Coconut installed: ' + $matrixCoconut)
    Write-Output ('VB-Matrix Standard installed: ' + $matrixStandard)
    if ($DryRun) { Write-Output 'DRYRUN mode: nessuna installazione, nessun riavvio.' }
    else {
        $msg = 'VB-Cable e VB-Matrix Coconut sono prodotti VB-Audio Software (www.vb-audio.com), donationware.' + [Environment]::NewLine +
               'Questo script scarica i setup ufficiali e li esegue separatamente; NL Audio Matrix non li ridistribuisce.' + [Environment]::NewLine +
               'Servono privilegi di amministratore e un riavvio di Windows. Proseguire?'
        $r = Show-Box $msg 'Warning' 'YesNo'
        if ($r -ne [System.Windows.Forms.DialogResult]::Yes) { exit 0 }
    }
    $didInstall = $false
    if (-not $SkipCable -and ($Force -or -not $cable)) {
        $cableSetup = Get-OfficialSetup $CableUrl 'VBCABLE_Driver_Pack46.zip' 'cable' 'VBCABLE_Setup_x64.exe'
        $code = Install-Official $cableSetup '-i -h' 'VB-Cable'
        $didInstall = $true
    } else { Write-Output 'VB-Cable: gia installato o saltato.' }
    if (-not $SkipMatrix -and ($Force -or -not $matrixCoconut)) {
        $matrixSetup = Get-OfficialSetup $MatrixUrl 'VBAudioMatrix_Setup_v2030.zip' 'matrix' 'VBAudioMatrixCoconut_Setup.exe'
        $code = Install-Official $matrixSetup '-h -i' 'VB-Matrix Coconut'
        $didInstall = $true
    } else { Write-Output 'VB-Matrix Coconut: gia installato o saltato.' }
    if ($DryRun) {
        Write-Output ('DRYRUN: installazione necessaria=' + $didInstall)
        exit 0
    }
    $quick = Join-Path $PSScriptRoot 'vbmatrix-quick-setup.ps1'
    if (-not (Test-Path -LiteralPath $quick)) { throw ('Quick setup non trovato: ' + $quick) }
    $runOnce = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\RunOnce'
    if (-not (Test-Path $runOnce)) { New-Item -Path $runOnce -Force | Out-Null }
    $cmd = 'powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File "' + $quick + '"'
    Set-ItemProperty -Path $runOnce -Name 'NLMatrixVBQuickSetup' -Value $cmd
    Write-Log ('RunOnce scheduled: ' + $cmd)
    $message = 'Installazione VB-Audio completata.' + [Environment]::NewLine +
               'Al prossimo accesso Windows, NL Matrix avviera automaticamente il motore VB-Matrix in background (solo una volta).' + [Environment]::NewLine +
               'Riavvia il PC per completare l installazione dei driver.'
    if ($NoRebootPrompt) {
        [void](Show-Box $message 'Information' 'OK')
        exit 0
    }
    $rb = Show-Box ($message + [Environment]::NewLine + [Environment]::NewLine + 'Riavviare ora?') 'Question' 'YesNo'
    if ($rb -eq [System.Windows.Forms.DialogResult]::Yes) {
        Write-Log 'reboot requested'
        Start-Process -FilePath 'shutdown.exe' -ArgumentList '/r /t 15 /c "NL Matrix: riavvio per completare VB-Audio"' -WindowStyle Hidden
    } else {
        [void](Show-Box 'Riavvia manualmente il PC quando vuoi. Al prossimo accesso parte il quick setup NL Matrix.' 'Information' 'OK')
    }
    exit 0
} catch {
    Write-Log ('ERROR: ' + $_.Exception.Message)
    if (-not $DryRun) { try { [void](Show-Box $_.Exception.Message 'Error' 'OK') } catch {} }
    Write-Output ('ERROR: ' + $_.Exception.Message)
    exit 1
}
