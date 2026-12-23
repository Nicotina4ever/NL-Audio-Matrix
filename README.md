# NL Audio Matrix / NL Audio Mixer

**Release corrente:** `0.6.6` (colonna destra a 3 sezioni staccabili, editor staccato senza sovrapposizioni).
Il pacchetto pronto per l'uso è nella cartella **`RELEASE/`**: installer, versioni
portable, estensione REAPER, preset e documentazione.

## Inizia qui

| Cosa vuoi fare | File (tutto in `RELEASE/`) |
|---|---|
| **Installare NL Audio Matrix** (modalità standard, senza test signing) | `RELEASE/INSTALL-NL-AUDIO-MATRIX.exe` |
| **Avviare Matrix senza installare** | `RELEASE/AVVIA-MATRIX.bat` oppure `RELEASE/Matrix/NLMatrixUI.exe` |
| **Avviare NL Audio Mixer senza installare** | `RELEASE/AVVIA-MIXER.bat` oppure `RELEASE/Mixer/NL Audio Mixer.exe` |
| **Installare l'estensione REAPER (ReaRoute)** | `RELEASE/REAPER/INSTALL-REAPER-EXTENSION.bat` |
| **Istruzioni REAPER** | `RELEASE/REAPER/README-REAPER.md` |
| **Preset Matrix / Mixer / ReaRoute** | `RELEASE/Matrix/Presets/`, `RELEASE/Mixer/Presets/`, `RELEASE/REAPER/Presets/` |
| **ZIP di backup / portabilità** | `RELEASE/Portable/` |
| **Guide, note sicurezza, release notes** | `RELEASE/Documentazione/` |
| **Riepilogo release e hash** | `RELEASE/LEGGIMI.md`, `RELEASE/BUILD_INFO.json`, `RELEASE/SHA256SUMS.txt` |

## Installazione consigliata
1. Doppio clic su `RELEASE/INSTALL-NL-AUDIO-MATRIX.exe`.
2. Scegli la **modalità standard** (senza test signing / senza driver NL): Matrix
   viene installato in `C:\NLMatrix` con Router, preset, scorciatoie e disinstallatore.
   Il driver NL auto-firmato non viene installato e non serve per l'uso normale.
3. Avvia **NL Audio Matrix** dal menu Start o dal desktop.

In alternativa usa le versioni portable: `RELEASE/AVVIA-MATRIX.bat` e
`RELEASE/AVVIA-MIXER.bat` (nessuna installazione, nessun driver).

## REAPER (ReaRoute)
ReaRoute ASIO è il componente ASIO di REAPER (installato con REAPER; verifica in
`Options > Preferences > Audio > Device > ASIO > ReaRoute ASIO`).

1. Esegui `RELEASE/REAPER/INSTALL-REAPER-EXTENSION.bat`: copia il ReaScript
   `NL_Audio_Matrix_ReaRoute.lua` in `%APPDATA%\REAPER\Scripts\NL Audio Matrix\`
   e i preset ReaRoute nelle cartelle Presets.
2. In REAPER: `Actions > Show action list > New action > Load ReaScript...`, seleziona
   il file installato ed esegui l'azione. Crea 4 tracce `NL Matrix 1..4` con input
   `ReaRoute 1..4`, armate e in monitor (testato con REAPER 7.83).
3. In Matrix carica `rearoute_4ch_matrix.json`; in Mixer carica
   `rearoute_4ch_mixer.json`; avvia il motore.

Se usi Apollo/Focusrite direttamente in REAPER, ReaRoute non serve: instrada
Matrix verso le uscite della scheda e registra gli ingressi hardware come sempre.

## Cosa è testato
- GUI Matrix e Mixer in VM: avvio/stop, caricamento profili, editor, avvisi
  endpoint offline, `Connessione rapida`, profili Mixer, wizard piattaforma.
- `NLMatrixUI.exe --guiverify`: 8/8 layout PASS; `NL Audio Mixer.exe --ui-selftest`: PASS.
- Estensione REAPER: ReaScript e installer verificati con REAPER 7.83;
  evidenza in `reports/gui-tests-20261221/56-reaper-tracks.png`.
- Dettagli e storico: `reports/TEST_STATUS.md`; evidenza GUI:
  `reports/gui-tests-20261221/README.md`.

## Limite noto del driver NL
Il driver NL auto-firmato non carica in modalità normale (Windows Code 52); per gli
endpoint NL Mic/Return serve la firma Microsoft (attestation/WHQL). In modalità
standard Matrix/Mixer usano gli endpoint già firmati (VB-Audio, ASIO/WASAPI
disponibili) e mostrano un avviso chiaro se un profilo richiede endpoint NL assenti.

## Struttura del progetto
| Percorso | Contenuto |
|---|---|
| `RELEASE/` | Pacchetto pronto: installer, Matrix, Mixer, REAPER, Portable, Documentazione, hash. Generato, non versionato. |
| `app/` | Sorgenti C++/JUCE di Matrix, Mixer, Router, EndpointCheck e profili. |
| `driver/` | Sorgenti del driver NL (SysVAD) e pacchetto driver. |
| `installer/` | Sorgenti dell'installer e del disinstallatore. |
| `tools/` | Build, test, harness VM, `assemble-release.ps1`, `reaper/` (sorgente estensione REAPER). |
| `docs/` | Documentazione tecnica (`ENGINE_V2`, `08_TOOLCHAIN_BUILD`, `REMOTE_AUDIO_SETUP`, rischi). |
| `reports/` | Evidenza dei test (`TEST_STATUS.md`, report finali, screenshot GUI). |
| `JUCE/` | Dipendenza JUCE 9 vendorizzata. |
| `vm/` | VM di test Windows 11 (~51,5 GB): non serve per l'uso quotidiano; contiene REAPER 7.83 e la build finale. Può essere spostata/eliminata separatamente. |
| `TASKS.md`, `DEVELOPMENT_STATE.md`, `ARCHITECTURE.md` | Backlog, stato di ripresa, architettura. |

## Build e aggiornamento della release
Il progetto senza `vm/` occupa circa 250 MB; `app/build` e `dist/` sono rigenerabili.

```powershell
# App (Matrix + Mixer + Router + EndpointCheck)
pwsh -NoProfile -File tools/build-app.ps1 -Targets NLMatrixRouter,NLMatrixUI,NLMatrixMixer,NLMatrixEndpointCheck -Reconfigure

# Pacchetti (installer, portable Matrix, portable Matrix+Mixer, portable Mixer)
pwsh -NoProfile -File tools/build-release.ps1
pwsh -NoProfile -File tools/build-parallel-portable.ps1 -SkipBuild
pwsh -NoProfile -File tools/build-mixer-portable.ps1 -SkipBuild

# Crea RELEASE/ pulita e rimuove dist/ (default); -KeepBuildDir per conservare dist/
pwsh -NoProfile -File tools/assemble-release.ps1
```

Dopo la build, `tools/assemble-release.ps1` copia installer, app, zip, estensione
REAPER e documentazione in `RELEASE/`, genera `LEGGIMI.md` e `SHA256SUMS.txt` e
rimuove `dist/`. Dettagli: `docs/08_TOOLCHAIN_BUILD.md`.

## Documentazione
- [RELEASE/LEGGIMI.md](RELEASE/LEGGIMI.md) — guida rapida della release.
- [RELEASE/REAPER/README-REAPER.md](RELEASE/REAPER/README-REAPER.md) — estensione REAPER.
- [reports/gui-tests-20261221/README.md](reports/gui-tests-20261221/README.md) — test GUI e correzioni.
- [reports/TEST_STATUS.md](reports/TEST_STATUS.md) — risultati verificati.
- [TASKS.md](TASKS.md) — backlog e stato attività.
- [DEVELOPMENT_STATE.md](DEVELOPMENT_STATE.md) — stato sintetico per riprendere.
- [ARCHITECTURE.md](ARCHITECTURE.md) — architettura generale.
- [docs/ENGINE_V2.md](docs/ENGINE_V2.md) — engine e tuning.
- [docs/08_TOOLCHAIN_BUILD.md](docs/08_TOOLCHAIN_BUILD.md) — toolchain e build.
- [docs/REMOTE_AUDIO_SETUP.md](docs/REMOTE_AUDIO_SETUP.md) — sessioni remote (SessionLinkPRO, Source-Connect, Cleanfeed).
- [docs/11_RISKS_LICENSES.md](docs/11_RISKS_LICENSES.md) — rischi, terze parti e distribuzione.
- [driver/sysvad-nl/README.md](driver/sysvad-nl/README.md) — driver kernel e test signing.
- [tools/vm/README.md](tools/vm/README.md) — harness VM e comandi di collaudo.
- `docs/history/` — documenti superati, solo consultazione storica.
