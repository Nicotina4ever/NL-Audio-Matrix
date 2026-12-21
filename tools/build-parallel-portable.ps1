[CmdletBinding()]
param([switch]$SkipBuild)
$ErrorActionPreference='Stop'
$workspace=Split-Path -Parent $PSScriptRoot
if(-not $SkipBuild){
    & pwsh -NoProfile -File (Join-Path $PSScriptRoot 'build-app.ps1') -Targets NLMatrixRouter,NLMatrixUI,NLMatrixMixer,NLMatrixEndpointCheck
    if($LASTEXITCODE -ne 0){throw 'Parallel application build failed'}
}
$package=Join-Path $workspace 'dist\NL-Audio-Matrix-and-Mixer-2026.11.17-portable'
New-Item -ItemType Directory -Path $package -Force|Out-Null
$variants=@(
    @{folder='Matrix';binary='NLMatrixUI.exe';source='app\build\NLMatrixUI_artefacts\Release\NLMatrixUI.exe';presets=@('rearoute_4ch_matrix.json','nl_endpoints_matrix.json','nl_endpoints_8ch_matrix.json','vbmatrix_vasio8_matrix.json')},
    @{folder='Mixer';binary='NL Audio Mixer.exe';source='app\build\NLMatrixMixer_artefacts\Release\NL Audio Mixer.exe';presets=@('rearoute_4ch_mixer.json','nl_endpoints_mixer.json','nl_endpoints_8ch_mixer.json','vbmatrix_vasio8_mixer.json')}
)
foreach($variant in $variants){
    $target=Join-Path $package $variant.folder
    New-Item -ItemType Directory -Path $target -Force|Out-Null
    Copy-Item -LiteralPath (Join-Path $workspace $variant.source) -Destination (Join-Path $target $variant.binary) -Force
    Copy-Item -LiteralPath (Join-Path $workspace 'app\build\NLMatrixRouter_artefacts\Release\NLMatrixRouter.exe') -Destination (Join-Path $target 'NLMatrixRouter.exe') -Force
    Copy-Item -LiteralPath (Join-Path $workspace 'app\build\NLMatrixEndpointCheck.exe') -Destination (Join-Path $target 'NLMatrixEndpointCheck.exe') -Force
    foreach($scriptName in @('vbmatrix-engine.ps1','vbmatrix-setup.ps1','vbmatrix-quick-setup.ps1')){
        Copy-Item -LiteralPath (Join-Path $workspace ('tools\vbmatrix\'+$scriptName)) -Destination (Join-Path $target $scriptName) -Force
    }
    Copy-Item -LiteralPath (Join-Path $workspace 'tools\vbmatrix\vbmatrix-engine-template.xml') -Destination (Join-Path $target 'vbmatrix-engine-template.xml') -Force
    $presetDir=Join-Path $target 'Presets'
    New-Item -ItemType Directory -Path $presetDir -Force|Out-Null
    foreach($preset in $variant.presets){
        Copy-Item -LiteralPath (Join-Path $workspace ('app\profiles\'+$preset)) -Destination (Join-Path $presetDir $preset) -Force
    }
}
$readme=@'
NL Audio Matrix + NL Audio Mixer — sviluppo parallelo 17/11/2026

Matrix\NLMatrixUI.exe: continuazione dell'interfaccia originale, con matrice,
patchbay, bus e clock indipendente per usare anche solo endpoint Windows.
Mixer\NL Audio Mixer.exe: interfaccia rapida 0.2.0, connessione guidata,
ritorno diretto/processo/capture, profili salva/carica e panic.

Le due interfacce usano lo stesso motore aggiornato. I loro progetti GUI hanno
formati diversi: apri i profili della matrice in NLMatrixUI e quelli del mixer
in NL Audio Mixer. Il mixer rifiuta i file di motore/matrice, senza convertirli
implicitamente in toni. Dal mixer puoi esportare il config motore.

La cartella non installa driver: usa ASIO, WASAPI e dispositivi virtuali Windows
gia' presenti. Gli endpoint NL Mic/Return richiedono il driver NLMatrixAudio
(installer VM test-signed); senza driver restano offline e non bloccano il resto. La VM TESTNLMATRIX ha
VB-CABLE 3.3.1.7 firmato, Windows normale e TESTSIGNING disattivato.
Non sono stati modificati i driver del PC principale.

Per la sessione: scegli il microfono fisico, invia al render virtuale e scegli
il suo capture nella piattaforma. Puoi lasciare il ritorno direttamente sulla
scheda. Se catturi anche il ritorno, escludilo dal suo invio (mix-minus).
I clock restano indipendenti, con SRC; Auto segue il formato ASIO. Il periodo
di un buffer non e' la latenza totale, che include driver, endpoint e rete.

Usa un solo engine alla volta sullo stesso invio virtuale per evitare somme
involontarie. I profili e le preferenze delle due applicazioni restano separati.
Tieni sempre il relativo NLMatrixRouter.exe accanto a ciascuna GUI.

Diagnostica: NLMatrixEndpointCheck.exe --probe e' read-only. I test con toni
richiedono una coppia render/capture esplicita e libera. Non indicare uscite
fisiche se non intendi ascoltare il segnale di test.

Prove: acquisizione Focusrite in VM, invio/capture reali, gain/mute/mix-minus,
SRC44.1->48, riapertura e breve soak; transitori iniziali restano dichiarati.
Le chiamate a piattaforme remote, hotplug fisico e stabilita' per ore richiedono
ancora collaudi specifici. Vedi la guida e reports/TEST_STATUS.md nel progetto.
'@
[IO.File]::WriteAllText((Join-Path $package 'LEGGIMI.txt'),$readme,[Text.UTF8Encoding]::new($false))
Copy-Item -LiteralPath (Join-Path $workspace 'docs\REMOTE_AUDIO_SETUP.md') -Destination (Join-Path $package 'GUIDA-SESSIONI.md') -Force
$entries=@(Get-ChildItem -LiteralPath $package -File -Recurse|Where-Object Name -notin @('SHA256SUMS.txt','BUILD_INFO.json')|ForEach-Object{
    [ordered]@{file=$_.FullName.Substring($package.Length+1);sha256=(Get-FileHash -LiteralPath $_.FullName).Hash}
})
@{product='NL Audio Matrix + NL Audio Mixer';mixerVersion='0.2.0';sourceCommit=(& git -C $workspace rev-parse HEAD);sourceDirty=[bool](& git -C $workspace status --porcelain);createdUtc=[DateTime]::UtcNow.ToString('o');driverPayload=$false;artifacts=$entries}|ConvertTo-Json -Depth 7|Set-Content -LiteralPath (Join-Path $package 'BUILD_INFO.json') -Encoding utf8
Get-ChildItem -LiteralPath $package -File -Recurse|Where-Object Name -ne 'SHA256SUMS.txt'|ForEach-Object{
    '{0}  {1}' -f (Get-FileHash -LiteralPath $_.FullName).Hash,$_.FullName.Substring($package.Length+1)
}|Set-Content -LiteralPath (Join-Path $package 'SHA256SUMS.txt') -Encoding utf8
Compress-Archive -LiteralPath @(Get-ChildItem -LiteralPath $package|Select-Object -ExpandProperty FullName) -DestinationPath "$package.zip" -Force
Write-Output "Parallel portable: $package"
Get-FileHash -LiteralPath "$package.zip"
