param(
    [switch]$Quiet
)
$ErrorActionPreference = 'Continue'
$script:DataDir = Join-Path $env:LOCALAPPDATA 'NL Audio Matrix\VBMatrix'
$script:LogPath = Join-Path $script:DataDir 'quick-setup.log'
if (-not (Test-Path -LiteralPath $script:DataDir)) { New-Item -ItemType Directory -Force -Path $script:DataDir | Out-Null }
function Write-Log([string]$m) { try { Add-Content -LiteralPath $script:LogPath -Value ((Get-Date -Format 'yyyy-MM-dd HH:mm:ss') + ' ' + $m) -Encoding UTF8 } catch {} }
function Show-Box([string]$Text, [string]$Icon = 'Information') {
    if ($Quiet) { return }
    try {
        Add-Type -AssemblyName System.Windows.Forms
        $i = [System.Windows.Forms.MessageBoxIcon]::Information
        if ($Icon -eq 'Error') { $i = [System.Windows.Forms.MessageBoxIcon]::Error }
        [void][System.Windows.Forms.MessageBox]::Show($Text, 'NL Audio Matrix - VB-Matrix', [System.Windows.Forms.MessageBoxButtons]::OK, $i)
    } catch {}
}
try {
    Write-Log 'quick setup started'
    $runOnce = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\RunOnce'
    if (Test-Path $runOnce) { Remove-ItemProperty -Path $runOnce -Name 'NLMatrixVBQuickSetup' -ErrorAction SilentlyContinue }
    $engine = Join-Path $PSScriptRoot 'vbmatrix-engine.ps1'
    if (-not (Test-Path -LiteralPath $engine)) { throw ('Motore script non trovato: ' + $engine) }
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $engine start -Quiet
    $code = $LASTEXITCODE
    Write-Log ('engine start exit=' + $code)
    if ($code -ne 0) { throw 'Avvio motore VB-Matrix non riuscito. Apri NL Matrix > Strumenti > VB-Matrix per riprovare.' }
    $marker = Join-Path $script:DataDir 'quick-setup.done'
    Set-Content -LiteralPath $marker -Value (Get-Date -Format 'o') -Encoding ASCII
    Write-Log 'quick setup completed'
    Show-Box 'NL Matrix: motore VB-Matrix avviato in background.' 'Information'
    exit 0
} catch {
    Write-Log ('ERROR: ' + $_.Exception.Message)
    Show-Box ($_.Exception.Message) 'Error'
    exit 1
}
