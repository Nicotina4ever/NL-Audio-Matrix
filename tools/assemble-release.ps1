param(
    [string]$BuildDir = (Join-Path (Split-Path -Parent $PSScriptRoot) 'dist'),
    [string]$ReleaseDir = (Join-Path (Split-Path -Parent $PSScriptRoot) 'RELEASE'),
    [switch]$KeepBuildDir
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot

if (-not (Test-Path -LiteralPath $BuildDir)) {
    throw "Build output non trovato: $BuildDir. Esegui prima build-release.ps1 e i build portable."
}
if ([System.IO.Path]::GetFullPath($ReleaseDir) -eq [System.IO.Path]::GetFullPath($root)) {
    throw 'ReleaseDir non puo essere la root del progetto.'
}
if ((Split-Path -Leaf $ReleaseDir) -ne 'RELEASE') {
    throw "ReleaseDir deve terminare con RELEASE (trovato: $(Split-Path -Leaf $ReleaseDir))."
}

$versionDir = Get-ChildItem -LiteralPath $BuildDir -Directory | Where-Object {
    (Test-Path -LiteralPath (Join-Path $_.FullName 'BUILD_INFO.json')) -and
    (@(Get-ChildItem -LiteralPath $_.FullName -Filter 'NL-Audio-Matrix-*-Setup*.exe' -File).Count -gt 0)
} | Select-Object -First 1
if ($null -eq $versionDir) { throw "Nessuna cartella versione con BUILD_INFO.json e installer in $BuildDir" }

$parallelDir = Get-ChildItem -LiteralPath $BuildDir -Directory | Where-Object {
    (Test-Path -LiteralPath (Join-Path $_.FullName 'Matrix\NLMatrixUI.exe')) -and
    (Test-Path -LiteralPath (Join-Path $_.FullName 'Mixer\NL Audio Mixer.exe'))
} | Select-Object -First 1
if ($null -eq $parallelDir) { throw "Nessuna portable Matrix+Mixer trovata in $BuildDir" }

$installer = Get-ChildItem -LiteralPath $versionDir.FullName -Filter 'NL-Audio-Matrix-*-Setup.exe' -File | Select-Object -First 1
if ($null -eq $installer) { $installer = Get-ChildItem -LiteralPath $versionDir.FullName -Filter 'NL-Audio-Matrix-*-Setup-test-signed.exe' -File | Select-Object -First 1 }
$matrixZip = Get-ChildItem -LiteralPath $versionDir.FullName -Filter 'NL-Audio-Matrix-*-portable.zip' -File | Select-Object -First 1
$parallelZip = Get-ChildItem -LiteralPath $BuildDir -Filter 'NL-Audio-Matrix-and-Mixer-*-portable.zip' -File | Select-Object -First 1
$mixerZip = Get-ChildItem -LiteralPath $BuildDir -Filter 'NL-Audio-Mixer-*-portable.zip' -File | Select-Object -First 1
if ($null -eq $installer) { throw 'Installer non trovato.' }
if ($null -eq $matrixZip) { throw 'ZIP portable Matrix non trovato.' }
if ($null -eq $parallelZip) { throw 'ZIP portable Matrix+Mixer non trovato.' }
if ($null -eq $mixerZip) { throw 'ZIP portable Mixer non trovato.' }

$build = Get-Content -LiteralPath (Join-Path $versionDir.FullName 'BUILD_INFO.json') -Raw | ConvertFrom-Json
$commit = if ($build.shortCommit) { $build.shortCommit } else { $build.commit }
$builtUtc = if ($build.builtUtc -is [datetime]) { $build.builtUtc.ToUniversalTime().ToString('yyyy-MM-dd HH:mm') + ' UTC' } else { [string]$build.builtUtc }

if (Test-Path -LiteralPath $ReleaseDir) { Remove-Item -LiteralPath $ReleaseDir -Recurse -Force }
$null = New-Item -ItemType Directory -Force -Path $ReleaseDir
$null = New-Item -ItemType Directory -Force -Path (Join-Path $ReleaseDir 'Portable')
$null = New-Item -ItemType Directory -Force -Path (Join-Path $ReleaseDir 'Documentazione')

Copy-Item -LiteralPath $installer.FullName -Destination (Join-Path $ReleaseDir 'INSTALL-NL-AUDIO-MATRIX.exe') -Force
Copy-Item -LiteralPath $matrixZip.FullName -Destination (Join-Path $ReleaseDir 'Portable') -Force
Copy-Item -LiteralPath $parallelZip.FullName -Destination (Join-Path $ReleaseDir 'Portable') -Force
Copy-Item -LiteralPath $mixerZip.FullName -Destination (Join-Path $ReleaseDir 'Portable') -Force
Copy-Item -LiteralPath (Join-Path $parallelDir.FullName 'Matrix') -Destination (Join-Path $ReleaseDir 'Matrix') -Recurse -Force
Copy-Item -LiteralPath (Join-Path $parallelDir.FullName 'Mixer') -Destination (Join-Path $ReleaseDir 'Mixer') -Recurse -Force
Copy-Item -LiteralPath (Join-Path $root 'tools\reaper') -Destination (Join-Path $ReleaseDir 'REAPER') -Recurse -Force

$docDir = Join-Path $ReleaseDir 'Documentazione'
foreach ($name in @('GUIDA-INSTALLAZIONE.txt','LEGGIMI-SICUREZZA.txt','RELEASE_NOTES.md')) {
    $src = Join-Path $versionDir.FullName $name
    if (Test-Path -LiteralPath $src) { Copy-Item -LiteralPath $src -Destination (Join-Path $docDir $name) -Force }
}
foreach ($name in @('GUIDA-SESSIONI.md','LEGGIMI.txt','BUILD_INFO.json','SHA256SUMS.txt')) {
    $src = Join-Path $parallelDir.FullName $name
    if (Test-Path -LiteralPath $src) {
        $destName = switch ($name) {
            'LEGGIMI.txt' { 'LEGGIMI-PORTABLE.txt' }
            'BUILD_INFO.json' { 'BUILD_INFO-PORTABLE.json' }
            'SHA256SUMS.txt' { 'SHA256SUMS-PORTABLE.txt' }
            default { $name }
        }
        Copy-Item -LiteralPath $src -Destination (Join-Path $docDir $destName) -Force
    }
}

Copy-Item -LiteralPath (Join-Path $versionDir.FullName 'BUILD_INFO.json') -Destination (Join-Path $ReleaseDir 'BUILD_INFO.json') -Force
foreach ($name in @('AVVIA-MATRIX.bat','AVVIA-MIXER.bat')) {
    Copy-Item -LiteralPath (Join-Path $root ('tools\release\' + $name)) -Destination (Join-Path $ReleaseDir $name) -Force
}
$leggimi = Get-Content -LiteralPath (Join-Path $root 'tools\release\LEGGIMI-RELEASE.md') -Raw
$leggimi = $leggimi.Replace('{{BUILD_ID}}', [string]$build.buildId).Replace('{{COMMIT}}', [string]$commit).Replace('{{VERSION}}', [string]$build.version).Replace('{{BUILT_UTC}}', $builtUtc)
Set-Content -LiteralPath (Join-Path $ReleaseDir 'LEGGIMI.md') -Value $leggimi -Encoding UTF8

$files = Get-ChildItem -LiteralPath $ReleaseDir -Recurse -File | Where-Object { $_.Name -ne 'SHA256SUMS.txt' } | Sort-Object FullName
$lines = foreach ($f in $files) {
    $rel = $f.FullName.Substring($ReleaseDir.Length).TrimStart('\','/')
    $hash = (Get-FileHash -LiteralPath $f.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
    "$hash  $rel"
}
Set-Content -LiteralPath (Join-Path $ReleaseDir 'SHA256SUMS.txt') -Value $lines -Encoding UTF8

$total = (Get-ChildItem -LiteralPath $ReleaseDir -Recurse -File | Measure-Object Length -Sum).Sum
Write-Host ('Release: ' + $ReleaseDir)
Write-Host ('Build: ' + $build.buildId + ' (' + $commit + ')')
Write-Host ('File: ' + @($files).Count + ', ' + [math]::Round($total / 1MB, 1) + ' MB')
Get-ChildItem -LiteralPath $ReleaseDir -Force | Select-Object Mode, Name, Length | Format-Table -AutoSize
if (-not $KeepBuildDir) {
    Remove-Item -LiteralPath $BuildDir -Recurse -Force
    Write-Host ('Build output rimosso: ' + $BuildDir)
}
