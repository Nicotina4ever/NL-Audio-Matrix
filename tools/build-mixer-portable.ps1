[CmdletBinding()]
param([switch]$SkipBuild)
$ErrorActionPreference = 'Stop'
$workspace = Split-Path -Parent $PSScriptRoot
$version = '0.2.0'
if (-not $SkipBuild) {
    & pwsh -NoProfile -File (Join-Path $PSScriptRoot 'build-app.ps1') -Targets NLMatrixRouter,NLMatrixMixer,NLMatrixEndpointCheck
    if ($LASTEXITCODE -ne 0) { throw 'Application build failed' }
}
$package = Join-Path $workspace "dist\NL-Audio-Mixer-$version-portable"
New-Item -ItemType Directory -Path $package -Force | Out-Null
$artifacts = @(
    @{ source = 'app\build\NLMatrixMixer_artefacts\Release\NL Audio Mixer.exe'; name = 'NL Audio Mixer.exe' },
    @{ source = 'app\build\NLMatrixRouter_artefacts\Release\NLMatrixRouter.exe'; name = 'NLMatrixRouter.exe' },
    @{ source = 'app\build\NLMatrixEndpointCheck.exe'; name = 'NLMatrixEndpointCheck.exe' }
)
$presetDir = Join-Path $package 'Presets'
New-Item -ItemType Directory -Path $presetDir -Force | Out-Null
Copy-Item -LiteralPath (Join-Path $workspace 'app\profiles\rearoute_4ch_mixer.json') -Destination (Join-Path $presetDir 'rearoute_4ch_mixer.json') -Force
Copy-Item -LiteralPath (Join-Path $workspace 'app\profiles\nl_endpoints_mixer.json') -Destination (Join-Path $presetDir 'nl_endpoints_mixer.json') -Force
Copy-Item -LiteralPath (Join-Path $workspace 'app\profiles\nl_endpoints_8ch_mixer.json') -Destination (Join-Path $presetDir 'nl_endpoints_8ch_mixer.json') -Force
foreach ($artifact in $artifacts) {
    Copy-Item -LiteralPath (Join-Path $workspace $artifact.source) -Destination (Join-Path $package $artifact.name) -Force
}
$guide = @'
NL Audio Mixer 0.2.0 — portable Windows x64

Avvio: estrai l'intera cartella e apri NL Audio Mixer.exe.
Lascia NLMatrixRouter.exe accanto al mixer. OBS non serve.
Questa portable non installa driver, non cambia i dispositivi predefiniti
di Windows e non modifica REAPER o UAD Console.

Dispositivi:
- Seleziona la tua scheda ASIO per acquisirne gli ingressi, oppure
  "Solo Windows (senza ASIO)" per usare capture/render/loopback WASAPI.
- Auto segue il formato ASIO corrente. In Solo Windows il grafo usa
  48000 Hz / 256 campioni; gli endpoint vengono ricampionati dal motore.
- "Aggiorna" rileva gli endpoint collegati senza cambiare le rotte in uso.
  Per un driver ASIO appena collegato, selezionalo in Dispositivi e Applica.
- Un driver che non accetta la sola maschera richiesta viene segnalato:
  il router non ritenta occupando tutte le uscite della scheda.

Sessione remota:
1. Premi Connessione. Scegli ingresso ASIO o Windows e i canali desiderati.
2. Scegli il render del dispositivo virtuale gia' installato per l'invio.
   Nella piattaforma scegli il suo capture corrispondente come microfono.
3. Ritorno diretto: scegli la scheda fisica nell'uscita della piattaforma;
   non vengono create catture del ritorno o monitor software NL.
4. Ritorno nel mixer: scegli processo o capture dedicato. Il ritorno e'
   escluso dall'invio (mix-minus). Chrome processo non isola singole schede.
5. Frequenza e buffer si scelgono in Dispositivi. Auto segue ASIO; gli
   endpoint hanno clock propri con SRC adattivo anche a rate nominali uguali.

Profili: menu Profili > Salva/Carica. Il caricamento lascia il motore fermo
finche' premi Avvia. PANIC silenzia tutte le destinazioni.
Le periferiche offline sono indicate nello stato e vengono ritentate dal
motore. La riconnessione conserva i canali selezionati; formati incompatibili
restano offline anziche' cambiare il routing.

Driver quotidiani: vengono usati quelli Windows gia' installati. Gli endpoint
NL Mic/Return richiedono il driver NLMatrixAudio (installer VM test-signed);
senza driver restano offline. Questa app non installa driver.
VB-CABLE: endpoint riusati come normali dispositivi Windows. VB-Matrix:
rispetta il routing/engine del fornitore e verifica ogni coppia effettiva.
La guida GUIDA-SESSIONI.md distingue prove effettuate e chiamate da collaudare.

Esportazione configurazione senza aprire dispositivi o la sessione salvata:
"NL Audio Mixer.exe" --export-engine-config progetto.json motore.json

Diagnostica read-only: NLMatrixEndpointCheck.exe --probe
Il test --verify-pair richiede render e capture espliciti, invia toni e rifiuta
endpoint con sessioni attive: usalo solo su una coppia virtuale dedicata.

Uscita: menu tray > Esci oppure Dispositivi > Esci da NL Audio Mixer.
La chiusura normale della finestra puo' ridurre l'app nella tray.
'@
[IO.File]::WriteAllText((Join-Path $package 'LEGGIMI.txt'), $guide, [Text.UTF8Encoding]::new($false))
Copy-Item -LiteralPath (Join-Path $workspace 'docs\REMOTE_AUDIO_SETUP.md') -Destination (Join-Path $package 'GUIDA-SESSIONI.md') -Force
$commit = & git -C $workspace rev-parse HEAD
$dirty = [bool](& git -C $workspace status --porcelain --untracked-files=normal)
[ordered]@{
    product = 'NL Audio Mixer'; version = $version; sourceCommit = "$commit"; sourceDirty = $dirty
    builtUtc = [DateTime]::UtcNow.ToString('o'); containsDrivers = $false
    binaries = @($artifacts | ForEach-Object {
        [ordered]@{ file = $_.name; sha256 = (Get-FileHash -LiteralPath (Join-Path $package $_.name) -Algorithm SHA256).Hash }
    })
} | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $package 'BUILD_INFO.json') -Encoding utf8
$hashes = @(Get-ChildItem -LiteralPath $package -File -Recurse | Where-Object { $_.Name -ne 'SHA256SUMS.txt' } |
    ForEach-Object { '{0}  {1}' -f (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash, $_.FullName.Substring($package.Length + 1) })
$hashes | Set-Content -LiteralPath (Join-Path $package 'SHA256SUMS.txt') -Encoding utf8
# Versioned directory only; do not remove existing distributions or test assets.
$zip = "$package.zip"
Compress-Archive -LiteralPath @(Get-ChildItem -LiteralPath $package | Select-Object -ExpandProperty FullName) -DestinationPath $zip -Force
Write-Output "Portable: $package"
Write-Output "ZIP: $zip"
Get-FileHash -LiteralPath $zip -Algorithm SHA256
