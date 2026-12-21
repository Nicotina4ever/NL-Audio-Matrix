# TOOLCHAIN & BUILD — NL Audio Matrix / NL Audio Mixer

**Aggiornato:** 21 dicembre 2026. Release corrente: `0.5.0-alpha 20261221-2030-819b25e`
(commit `819b25e`).

## Release pronta
La cartella `RELEASE/` nella root è il pacchetto pronto per l'utente: installer,
versioni portable Matrix/Mixer, estensione REAPER, preset, documentazione,
`BUILD_INFO.json` e `SHA256SUMS.txt`. È generata da `tools/assemble-release.ps1`
e non è versionata. `dist/` e `app/build/` sono output temporanei rigenerabili:
dopo l'assemblaggio `dist/` viene rimosso e la prima build successiva ricompila
da zero.

## Requisiti
- Windows 10/11 x64.
- Visual Studio 2022 Build Tools con workload C++ x64 (MSVC v143) e Windows SDK.
- CMake ≥ 3.22 e Ninja (inclusi nei Build Tools; gli script usano il percorso
  `D:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\...`).
- JUCE 9 vendorizzato in `JUCE/` (non riscaricare/modificare).
- Per il driver: WDK NuGet (cache locale rigenerata da `driver/build-driver.ps1`) e
  test signing solo su VM.
- Python (runtime DSH) per analyzer/harness.

## Build applicazione
```powershell
pwsh -NoProfile -File tools/build-app.ps1 -Targets NLMatrixRouter,NLMatrixUI,NLMatrixMixer,NLMatrixEndpointCheck -Reconfigure
```

Target principali: `NLMatrixRouter` (engine v2), `NLMatrixUI` (Matrix), `NLMatrixMixer`
(Mixer), `NLMatrixEndpointCheck` (diagnostica WASAPI), più i tool diagnostici e
`NLMatrixRouterLegacy` per confronto. Artefatti in
`app/build/<Target>_artefacts/Release/<Target>.exe`. La build è rigenerabile da zero
(nessuna cache oggetti conservata).

## Build pacchetti e RELEASE
```powershell
# Installer Matrix + portable Matrix-only
pwsh -NoProfile -File tools/build-release.ps1

# Portable Matrix + Mixer (con -SkipBuild impacchetta i binari esistenti)
pwsh -NoProfile -File tools/build-parallel-portable.ps1 -SkipBuild

# Portable Mixer-only
pwsh -NoProfile -File tools/build-mixer-portable.ps1 -SkipBuild

# Assembla RELEASE/ pulita e rimuove dist/ (usare -KeepBuildDir per conservare dist/)
pwsh -NoProfile -File tools/assemble-release.ps1
```

Gli script di build scrivono in `dist/`. `assemble-release.ps1` copia installer,
Matrix/Mixer, ZIP, estensione REAPER e documentazione in `RELEASE/`, genera
`LEGGIMI.md` e `SHA256SUMS.txt`, e per default elimina `dist/`.

## Test e verifica
- Layout GUI Matrix (8/8 temi/lingue/risoluzioni):
  `app/build/NLMatrixUI_artefacts/Release/NLMatrixUI.exe --guiverify <cartella>`.
- Selftest Mixer (senza aprire audio):
  `"NL Audio Mixer.exe" --ui-selftest <file.json>`.
- Estensione REAPER: sorgente in `tools/reaper/` (ReaScript + installer + preset);
  testata con REAPER 7.83, crea 4 tracce `NL Matrix 1..4` con input ReaRoute 1..4.
  Installer: `RELEASE/REAPER/INSTALL-REAPER-EXTENSION.bat`.
- Evidenza GUI/REAPER: `reports/gui-tests-20261221/`; stato completo:
  `reports/TEST_STATUS.md`.
- VM di test: `vm/` (Windows 11, REAPER 7.83, build finale; ~51,5 GB, non serve per
  l'uso quotidiano). Harness: `tools/vm/README.md`.

## Build driver (solo VM)
```powershell
pwsh -NoProfile -File driver/build-driver.ps1        # usa/ripristina WDK NuGet
pwsh -NoProfile -File driver/install-test.ps1 -ConfirmInstall   # solo VM con test signing
```

Firma test e installazione restano confinate alla VM; nessun driver sul PC di
lavoro. Il driver NL auto-firmato non carica in modalità normale (Code 52): per
gli endpoint NL Mic/Return serve la firma Microsoft (attestation/WHQL).
L'installer in modalità standard non installa il driver. Dettagli:
`driver/sysvad-nl/README.md` e `driver/test/*`.

## Verifica release
- `RELEASE/SHA256SUMS.txt` — impronte di tutti i file della release.
- `RELEASE/BUILD_INFO.json` — build, commit, hash UI/router/driver.
- `RELEASE/Documentazione/` — guida installazione, note sicurezza, release notes,
  guida sessioni remote, BUILD_INFO portable.
- `reports/TEST_STATUS.md` e `reports/gui-tests-20261221/README.md` — evidenza.
