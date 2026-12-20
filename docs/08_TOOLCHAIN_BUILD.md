# TOOLCHAIN & BUILD — NL Audio Matrix v2

## Consegna parallela Matrix originale + Mixer0.2.0

```powershell
pwsh -NoProfile -File tools/build-parallel-portable.ps1
```

Compila router, MatrixUI, Mixer e checker. Produce
`dist/NL-Audio-Matrix-and-Mixer-2026.11.17-portable.zip`, cartelle Matrix/Mixer
separate, guida e manifest SHA256, nessun driver/DLL proprietario. Con
`-SkipBuild` impacchetta i binari esistenti. Lo script guest
`tools/vm/Install-ParallelApps.Guest.ps1` verifica ZIP e tutti i file prima di
creare collegamenti desktop nella sola VM. Il collaudo VM usa le fasi
Deploy/Run/Collect di `Run-StandardWindowsAudioCheck.ps1`; vedi tools/vm/README.

## Mixer quotidiano 0.2.0 (17 novembre 2026)

```powershell
pwsh -NoProfile -File tools/build-app.ps1 -Targets NLMatrixRouter,NLMatrixMixer,NLMatrixEndpointCheck
pwsh -NoProfile -File tools/Test-IndependentClock.ps1
pwsh -NoProfile -File tools/Test-MixerConfig.ps1
pwsh -NoProfile -File tools/build-mixer-portable.ps1 -SkipBuild
```

`build-mixer-portable.ps1` senza `-SkipBuild` compila prima i due target.
Produce `dist/NL-Audio-Mixer-0.2.0-portable/` e ZIP, con guida, SHA256SUMS e
BUILD_INFO; non include driver e non installa nulla. Mixer e router rimangono
affiancati. Il build helper risolve il repository dalla posizione dello script
e accetta sia array PowerShell sia target separati da virgole in `pwsh -File`.

La portable include anche `NLMatrixEndpointCheck.exe` (binario standalone in
`app/build/`), diagnostica WASAPI generica. Le prove con invio reale richiedono
una coppia render/capture esplicita e libera; non eseguire su routing del
fornitore non noto. Test GUI isolato senza aprire audio o la sessione utente:
`"NL Audio Mixer.exe" --ui-selftest reports/mixer-020-ui/selftest.json`.
Wizard/profili: `tools/Test-MixerRemoteSetup.ps1`; E2E driver:
`tools/Test-SignedEndpointRoute.ps1 -RenderEndpoint ... -CaptureEndpoint ...`.

Le due suite sopra usano solo export, validazione e sorgenti/sink di test con
un endpoint inesistente esplicito; non aprono hardware. Per usare l'export
della GUI senza leggere/scrivere la sessione utente:

```powershell
& 'app/build/NLMatrixMixer_artefacts/Release/NL Audio Mixer.exe' --export-engine-config progetto.json motore.json
```

**Aggiornato:** 27 ottobre 2026. Questo documento sostituisce il piano toolchain
originale (storico in `docs/history/legacy-docs/08_TOOLCHAIN_BUILD.md`).

## Requisiti

- Windows 10/11 x64.
- Visual Studio 2022 Build Tools con workload C++ x64 (MSVC v143) e Windows SDK.
- CMake ≥ 3.22 e Ninja (inclusi nei Build Tools; il percorso usato dagli script
  è `D:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\...`).
- JUCE 9 già vendorizzato in `JUCE/` (non riscaricare/modificare).
- Per il driver: WDK NuGet in `tools/wdk-packages/` (cache locale, non
  ricreare copie; `driver/build-driver.ps1` la ripristina da NuGet se manca) e
  test signing solo su VM.
- Python (runtime DSH) per analyzer/harness: `C:\Users\Nicola\.dsh\...\python.exe`.

## Build applicazione

Lo script prepara l'ambiente VC++ e invoca CMake/Ninja:

```powershell
pwsh tools/build-app.ps1 -Targets NLMatrixRouter,NLMatrixUI,NLMatrixDriverAudioTest
pwsh tools/build-app.ps1 -Targets NLMatrixRouterLegacy   # A/B legacy
```

Target disponibili: `NLMatrixRouter` (engine v2), `NLMatrixUI` (GUI),
`NLMatrixDriverAudioTest` (recorder/player/latency), `NLMatrixRouterLegacy`
(motore pre-refactor congelato per confronto), più i tool diagnostici
(`NLMatrixLive`, `NLMatrixBridge`, `NLMatrixProbe`, `NLMatrixLoopbackTest`).

Artefatti: `app/build/<Target>_artefacts/Release/<Target>.exe`.
La directory `app/build` contiene CMakeCache/build.ninja e gli artefatti; la
cache oggetti è stata archiviata in `da_eliminare/…/build-cache-app-obj` durante
il cleanup del 2026-10-27: la prima build ricompila da zero (nessun problema).

Build manuale equivalente:

```powershell
cmd /c "call ""D:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"" && cmake --build app\build --config Release --target NLMatrixRouter"
```

## Build driver (solo VM)

```powershell
pwsh driver/build-driver.ps1        # usa WDK locale in tools/wdk-packages
pwsh driver/install-test.ps1 -ConfirmInstall   # solo VM con test signing
```

Firma test e installazione restano confinate alla VM; nessun driver sul PC di
lavoro. Dettagli: `driver/sysvad-nl/README.md` e `driver/test/*`.

## Verifica

- La build produce gli eseguibili e li lascia in `app/build/.../Release`.
- Hash/verifica deployment: `tools/Deploy-NLMatrix-ToVM.ps1` e `vm/baseline/*.sha256`.
- Collaudo: `tools/vm/README.md` (Run-ContinuityTest, Run-FinalAcceptance,
  Run-ClockIsolation) + `tools/analyze_continuity.py` 1.2.0.
- Evidenze e stato: `reports/TEST_STATUS.md`, `reports/engine/FINAL_STATUS.md`.
