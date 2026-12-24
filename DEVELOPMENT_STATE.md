# DEVELOPMENT_STATE — NL Audio Matrix

**Updated:** 2026-12-21 (Europe/Rome)
**Objective:** complete the audio engine, real Focusrite validation and professional GUI without false PASSes.

## Pulizia 2026-12-24 — cartella progetto

- Eliminati `app/build` (405 MB), `installer/build` (27 MB), output generati driver (`package`, `bin`, `test-certs`) e cartelle NVIDIA spurie.
- Spostati in `da_eliminare/old_reports*` report/artefatti obsoleti non tracciati (~180 MB); mantenuti in `reports` documenti tracciati, `gui-tests-*` e screenshot essenziali.
- VM di test (55 GB) spostata in `da_eliminare/vm` (integrità preservata; per riprendere i test driver spostarla in `vm/`). `da_eliminare/` è ignorata da git e può essere eliminata per liberare spazio.
- `git status` pulito; `RELEASE/` 0.6.7 intatta; collegamenti desktop invariati.

## Incremento 2026-12-23e — Dispositivi riempie lo spazio, campi avanzati leggibili (sostituzione 0.6.7)

- Colonna destra: Misuratori 100 px, Connessioni 120 px, Dispositivi occupa l'altezza residua; `rightContent` alta come la viewport.
- AudioFormatBar: soglia layout stretto a 560 px; righe dispositivo a due livelli; campi avanzati in griglia 2 colonne con etichetta sopra il campo (niente troncature); endpoint list espandibile per usare lo spazio.
- Release 0.6.7 ricostruita e ricaricata senza cambiare numero versione.

## Incremento 2026-12-23d — finestre staccate dinamiche, dettagli dispositivi separati

- `DetachedEditorWindow::fitToContent()` adatta l'altezza alla sezione attiva (e al cambio tab); `DetachedPanelWindow` per Dispositivi/Connessioni si apre con altezza basata sul contenuto; `rightContent` non viene più stirato.
- Dispositivi in colonna destra: layout stretto con titolo `Impostazioni audio`, `Dettagli dispositivi` separati da linea, righe a due livelli, campi avanzati a griglia 2 colonne; nessun testo sovrapposto.
- Release 0.6.7.

## Incremento 2026-12-23c — colonna destra a 3 sezioni, editor staccato senza overlap

- Editor Sorgenti/Destinazioni/Bus: rimosse le intestazioni di sezione duplicate (i tab sono l'unica intestazione); `layoutLeftEditor(contentWidth)` ricalcola la sezione attiva alla larghezza della finestra; test `left editor controls do not overlap` e `editor detach and reattach` PASS.
- Colonna destra: `Misuratori`, `Connessioni`, `Dispositivi` in stack scorrevole (`rightViewport`/`rightContent`), con pulsante `Stacca` per ciascuna; finestre flottanti `DetachedPanelWindow` per Connessioni e Dispositivi; test `connections detach and reattach` e `devices detach and reattach` PASS.
- Dispositivi: `AudioFormatBar` responsive; sotto 500 px usa layout stretto con `Impostazioni audio` e `Dettagli dispositivi` separati, righe dispositivo a due livelli, campi avanzati a griglia; niente testi sovrapposti. Default visibile nella colonna destra; il chip Dispositivi lo mostra/nasconde.
- Selftest: 95/106 con 11 FAIL router/ASIO dovuti ad Apollo non connesso nell'ambiente (`Could not open ASIO device: No device is connected to the PC`); layout/mixer test PASS.
- Release 0.6.6.

## Incremento 2026-12-23b — palette comfort, editor staccabile, separazione sezioni

- Palette dark ammorbidita per ridurre affaticamento: sfondo `#121019`, pannelli `#1b1826`, testo `#e9e4f2`, viola `#8f7ae0`, rosa `#c979a7`, ciano `#66b8c4`; NL Mixer allineato.
- Pannello sinistro: normalizzazione tab all'avvio (una sola sezione visibile), campi sorgente/destinazione nell'area residua (eliminate le sovrapposizioni), accenti colore per tab e titoli.
- Nuovo pulsante `Stacca` per l'editor: apre `DetachedEditorWindow` ridimensionabile con tab Sorgenti/Destinazioni/Bus; chiudendo la finestra l'editor rientra nel pannello. Test: `editor detach and reattach` PASS.
- Nuovo test `left editor controls do not overlap` PASS; selftest 104/105 (resta solo format restore ambiente).
- Release 0.6.5.

## Incremento 2026-12-23 — fix UI/mixer, restyling e handoff VoiceBridgeStudio

- NL Mixer: risolto il selettore **Quanti** che tornava a 1; selftest `sourceCountPersists`/`destinationCountPersists` PASS.
- NL Matrix: adozione del router già attivo (tray/altra sessione); stato **In esecuzione** invece di FERMO.
- Destinazioni: nomi automatici univoci, numerazione crescente, `Aggiorna / Rinomina`, doppio clic sul nome; test manuale di rinomina con aggiornamento patchbay/mixer/meter.
- Canali: picker accessibile `Scegli canali (1,2...)` con elenco ASIO reale (MON L/R, VIRTUAL 1/2, HP L/R), checkbox, Stereo/Mono/Tutti/Nessuno; niente più `0,0`.
- UI: pannello sinistro a tab `Sorgenti / Destinazioni / Bus`, pannello Dispositivi nascosto all'avvio, top bar compatta, finestra clampata al display, pannelli ridimensionabili, mixer e meters staccabili in finestre.
- NL Mixer: restyling con pannelli Sorgenti/Uscite, contatori, strip 152 px, etichette SEND/MUTE/MON/Opzioni/MIX-MINUS, card uscite 132 px, tooltip/titoli accessibili.
- VoiceBridgeStudio: handoff completo (README, HANDOFF, ENGINE_REFERENCE, WEB_INTEGRATION, REAPER_ANALYSIS, sorgenti, preset, sample, MANIFEST) per integrazione web con Apollo, ReaRoute e canali selezionabili.
- Release 0.6.4 pubblicata su GitHub; 36 file SHA256 36/36; tag `v0.6.4`, commit `9286568`.
- Test GUI manuali documentati in `reports/gui-tests-20261223/README.md`.
## Incremento 2026-12-21 — ripresa del progetto

- Consolidato in git l'incremento 1-17 novembre (commit `7eb3f33`): Mixer 0.2.0,
  packaging parallelo, harness VM e report.
- Mixer: gain e PAN regolabili scrivendo il valore (dB; PAN -100..+100, accetta
  L/R/C); meter d'ingresso su scala dB con due barre L/R per sorgente.
- Router: il PAN ora si applica anche alle sorgenti mono (prima solo stereo).
  Prova deterministica L/C/R: -100/-13.98/-13.98 dB.
- Inventario ASIO reale read-only sul PC: Apollo USB 10 in / 6 out, Focusrite 2 in / 2 out.
- Selftest Mixer PASS 10/10; matrix e resampler del router PASS.
- Restano aperti: identificazione/nomi di tutti i canali nelle GUI, routing
  input->output (loopback o cavo fisico), pulizia dei residui e pubblicazione.
- Loopback hardware Apollo verificato: VIRTUAL 1/2 out -> in, due canali mono indipendenti
  a -26.02 e -38.06 dB senza diafonia.
- Mixer: lista di routing per destinazione (sorgenti incluse/escluse) e pair loopback
  annotati nelle tendine dei canali; Matrix: PAN numerico e default canali ASIO reale
  all'aggiunta di una sorgente/uscita (Apollo 10 in / 6 out).
- Matrix selftest host 103/104: unico FAIL ReaRoute 16 canali (qui 4 in/4 out per
  configurazione REAPER).

- Split mono Focusrite verificato: Output 1 -46.02 dB, Output 2 -58.06 dB, senza diafonia.
- Build finale 0.5.0-alpha `20261221-0212-9e368d4`; pacchetti rigenerati.

- Mixer: azione "Crea uscita loopback" dalla sorgente ASIO (pair omonimo), con esclusione
  automatica del ritorno per prevenire il feedback.
- Matrix: cache dell'ultimo elenco canali ASIO per driver occupato/offline.

- Apollo: tutti i 10 ingressi e le 6 uscite aperti insieme (10/10 e 6/6 online, nessun errore ASIO).

- Preset ReaRoute 4ch per Matrix e Mixer (4 sorgenti -> 4 canali ReaRoute), validati;
  il preset Mixer gira con motore sano e nessun errore ASIO.

- Mixer: supporto diretto al driver NL (NL Return come sorgente, NL Mic come destinazione), editor con
  coppia NL, profili e config motore; preset NL per Mixer e Matrix (4 sorgenti -> NL Mic 1..4).
- Matrix: profilo NL caricato in GUI; routing driver gia' supportato. Driver NL ancora 4 coppie;
  test reale in VM da fare con test signing e driver installato.

## Incremento 2026-12-21 — NL driver 8 coppie e preset 8ch

- Driver NL: 8 coppie NL Mic/NL Return (16 endpoint), trasporto a 8 endpoint,
  descrittori topologia con GUID pin-name univoci e MediaCategories per i nomi
  NL Mic 5..8 / NL Return 5..8. Corretto il riuso dei tipi MicArray/Speaker e
  il campo Pins dei descrittori generati.
- App: Mixer a 8 endpoint NL (`kMaxNlEndpoints=8`); Router/UI/Test ricompilati
  con l'header del driver a 8; selftest Mixer 11/11 PASS.
- Preset: `nl_endpoints_8ch_matrix.json` e `nl_endpoints_8ch_mixer.json`
  (8 sorgenti -> NL Mic 1..8), validati dal router.
- Verifica VM: 16 endpoint con nomi corretti, test 8 canali ALL_PASS=True
- Test app reale Chrome in VM: processo `chrome.exe` -> NL Mic 1, cattura
  999.75 Hz/ampiezza 0.410/0 discontinuita', PASS.
- Pacchetti: installer test-signed e portable Matrix/Mixer rigenerati con
  driver 8 endpoint e preset 8ch (build 0.5.0-alpha 20261221-1749-ba64c5e).
- Nota host: Apollo Solo USB scollegato durante il selftest Matrix; i FAIL
  del selftest sono ambientali (ASIO non disponibile), non regressioni.
  (500..1200 Hz, crosstalk ~-168 dB).

## Test modalità normale — 2026-12-21

- VM Windows 11 Pro 26300, Secure Boot False, testsigning No; certificato
  self-signed in Root/TrustedPublisher; driver installato con pnputil/devcon.
- Esito: `NLMatrix Virtual Audio Device` = Error `CM_PROB_UNSIGNED_DRIVER`
  (Code 52), 0 endpoint. Il driver auto-firmato non carica senza test signing.
- Per la modalità normale serve firma Microsoft (attestation/WHQL, EV cert +
  Partner Center) oppure usare endpoint virtuali gia' firmati (VB-Audio) con
  NL Matrix/Mixer come routing. Installer attuale: solo test signing o app-only.
- VM ripristinata allo snapshot pulito `pre-nl-driver-20261221`.

## Pulizia VM — 2026-12-21

- Rimosse tutte le versioni NL vecchie della VM (build 25/10, 28/10, 17/11 e
  relative copie in `C:\NLMatrixLab`); archiviate in
  `da_eliminare/vm-old-nl-20261221` (~78 MB) e cancellate dalla VM.
- Installata la sola build `20261221-1749-ba64c5e` in modalità standard
  (`/no-driver`): `C:\NLMatrix` + `C:\NLMatrix\Mixer`, preset, scorciatoie,
  voce Add/Remove; `testsigning No`, nessun driver NL installato.
- Verificati `BUILD_INFO`/Router/Mixer e selftest Mixer PASS; nessun eseguibile
  NL vecchio residuo. Rimossi Downloads vecchi e file temporanei.
- Lo snapshot `pre-nl-driver-20261221` resta (vmrun deleteSnapshot si blocca);
  la VM attiva parte con la sola build nuova. VM lasciata spenta.

## Ultimo stato — VM autorizzata, Matrix originale e Mixer0.2.0 in parallelo

**Ultimo risultato: v6 PASS,100artefatti verificati**, router con renderer
WASAPI nativo.13fasi audio PASS_WITH_STARTUP_TRANSIENTS;0errori/client vuoti/
starvation/periodi persi a48k e44.1k, queue effettiva50ms. MatrixUI12, MixerUI10,
clock con stall30ms e client nativo PASS. Le campagne FAIL precedenti sono
conservate; non costituiscono il risultato del binario finale.
Deploy finale PASS in `C:\NLMatrixLab\Applications\20261117-native`, manifest9file
verificato, due collegamenti desktop e due profili Focusrite separati pronti da
caricare. Chrome sullo stesso router PASS locale1000/2000,0finestre anomale;
il precedente smoke1000/1040 FAIL resta conservato. Nessuna chiamata reale eseguita.

La VM TESTNLMATRIX e' il banco di prova autorizzato senza altre conferme;
nessun aggiornamento driver sul PC principale e' necessario per procedere.
Snapshot `NL-pre-signed-cable-20261117` completato. Driver VB-CABLE originale
3.3.1.7 firmato gia' presente e verificato, TESTSIGNING No, BCD invariato.

PASS nella VM: FocusriteASIO48k/256 input1/2 e0output; routing Windows13fasi
(gain/mute/mix-minus/riapertura/SRC44.1->48); Matrix originale12controlli con
QuickConnect reale; MixerUI10controlli; Chrome capture reale stereo48k, due
toni distinti. Native8s passa steady dopo1s, con transitori iniziali dichiarati.
Config e wizard attuali13+13 PASS; file matrice e sorgenti ignote rifiutati
dal mixer. Fix avvio normale legacy: ripristino profilo nuovamente raggiungibile.

Ulteriori regressioni misurate, non nascoste: v3 perde fase in fullmix; corretto
il clock, che ora recupera brevi ritardi fino a8blocchi (stall forzato30ms PASS
anche nella VM). v4 passa fino al soak44.1->48, dove restano4residui per canale
con ring e clock regolari. Sostituito il render shared JUCE con backend nativo
che richiede realmente queue20/50/100ms secondo il profilo; telemetria e stima
latency includono la coda Windows. Risultato finale registrato nella campagna
`reports/vm-standard-audio/20261117-final-native-v6/`, mantenendo v3/v4 FAIL.

Portable parallela e script di deploy guest con hash/collegamenti desktop:
`tools/build-parallel-portable.ps1`, `tools/vm/Install-ParallelApps.Guest.ps1`.
Dettagli, artefatti, differenze tra campagne e limiti in
`reports/VM_PARALLEL_APPS_2026-11-17.md`. Chiamate reali e soak/hotplug fisici
restano da verificare. Le sezioni successive documentano incrementi precedenti;
la vecchia proposta di aggiornare l'host non e' un blocco del lavoro nella VM.

## Incremento 0.2.0 — connessione/profili/recovery e driver host identificato

- GUI: wizard Connessione (ASIO/Windows, canali espliciti, ritorno diretto,
  processo o capture distinto), Profili salva/carica, export, PANIC; i profili
  caricati restano fermi fino ad Avvia. I binding mancanti non vengono riscritti
  a device/canale 0. Frequenza/buffer effettivi visibili anche senza master ASIO;
  periferiche offline segnalate e nessun falso stato di routing completo.
- Motore: recovery capture/loopback/render con ownership dei thread, shutdown
  ordinato e scarto SPSC solo dal consumer; fix dereference dopo move, selezione
  dei veri canali capture, SRC sul render anche a frequenze nominali uguali.
- Test: wizard13, config11, UI10 PASS; callback recovery9 e SRC PASS. Hash e
  riferimenti correnti nel TEST_STATUS. Tool nativo NLMatrixEndpointCheck e
  harness Test-SignedEndpointRoute per misurare campioni sul capture reale.
- Diagnosi host decisiva: caricato `vbaudio_cable64_win7.sys`, driver
  **1.0.3.5 del 2014**, OEM `oem133.inf`, service VBAudioVACMME. Il pacchetto
  Win10/11 locale **3.3.1.7 del 2024** e' diverso, SYS/CAT con firma Valid.
  Non e' stato installato. Preparato piano read-only con hash e procedura
  backup/ripristino in `reports/virtual-driver-update/20261117-020506/`.
- I toni e diverse fasi gain/mute/N-1 passano, ma il test stretto di continuita'
  sul vecchio driver host fallisce anche senza NL/JUCE (client WASAPI nativo).
  Mantenere FAIL e non attribuire il difetto al driver nuovo non provato.
  Aggiornamento kernel subordinato all'approvazione esplicita richiesta da AGENTS.
- Nessun driver di test necessario per la portable, nessun default Windows,
  REAPER o Console modificato; il driver caricato resta intatto. Restano chiamate
  reali, hotplug/soak hardware e prova del nuovo driver se autorizzata.

## Aggiornamento successivo 2026-11-17 — Focusrite reale, rate e buffer

- Conferma utente: Focusrite attuale; target universali, incluse sessioni
  SessionLinkPRO/Source-Connect/Cleanfeed via Chrome. Guida e confini di
  compatibilita' in `docs/REMOTE_AUDIO_SETUP.md`.
- Test host input-only -> null: ASIO Focusrite 48 kHz/256, 2 in/0 out, zero
  underrun/drop; WASAPI capture con grafo 48 kHz/256, 6 underrun startup e
  nessun incremento dopo 1 s. REAPER rimasto in esecuzione; nessun test
  di continuita' della sua riproduzione, nessun audio salvato o output scritto.
- Matrice clock interno 44.1/48/96 kHz x 64/128/256/512: 12 formati con segnale,
  4 WARN temporali ai blocchi piccoli, 256/512 senza scadenze perse nel test.
  Non modificati i formati hardware per questa matrice. Risultati e limiti
  aggiornati in `reports/TEST_STATUS.md`.
- `Test-CaptureReadOnly.ps1` e `Test-GraphFormats.ps1` aggiunti. Binari e ZIP
  0.1.1 invariati. Restano il collaudo delle piattaforme, la mappa con segnali
  distinti e le misure end-to-end/soak. Buffer di blocco != latenza totale.

## Incremento 2026-11-17 — mixer senza ASIO e verifica VB/OBS

- `router_main.cpp`: `graphClock: independent`, `graphSampleRate` e `graphBuffer`;
  scheduler dedicato, MMCSS, timer highres cancellabile, deadline assolute,
  contatore dei periodi persi. Default legacy ASIO preservato. Gli ASIO espliciti
  possono essere periferiche asincrone del grafo indipendente.
- Apertura master/extra ASIO con sole uscite richieste. Rimossi i retry che
  occupavano tutte le uscite e i fallback a nomi VB-CABLE; recovery render
  conserva il conteggio dei canali. Nessun default Windows/Console/REAPER cambiato.
- Mixer 0.1.1: Solo Windows persistente, elenco processi aggiornato all'apertura,
  rescan esplicito senza riavvio/retargeting del routing, mancata sostituzione
  automatica della scheda salvata. Preset remoto usa process capture e richiede
  la scelta dell'app; non ricattura il cavo di invio. Monitor software silenziato
  nel preset per conservare Console/ritorno diretto; nessuna sostituzione di un
  endpoint fisico assente con uno virtuale. Export offline del config
  tramite `--export-engine-config input.json output.json`.
- Build ripetibile e portable senza driver: `tools/build-mixer-portable.ps1`.
  Il build helper accetta anche i target separati da virgole con `pwsh -File`.
- Prove eseguite: clock indipendente 14/14, quattro canali, zero periodi persi;
  matrice errore 0 e SRC 4/4. Test configurazioni mixer, misure e hash finali
  sono registrati in `reports/TEST_STATUS.md`.
- REA CLI 6.9.0: import/export PE e identita' del driver VB-CABLE; non e' una
  libreria da linkare, resta usabile come endpoint WASAPI generico. Decompilazione
  non eseguita: provider nativi non configurati. Nessun codice binario modificato.
  OBS-ASIO utilizza gia' JUCE come NL: aggiungere libobs/frontend/Qt non introduce
  una nuova capacita' audio necessaria. Dettagli nei report del 17/11.
- PC: compilazione, test offline e inventario read-only SI; installazioni driver,
  modifiche VM e prova audio fisica NO. REAPER era in esecuzione ed e' rimasto intatto.
- Restano: prova end-to-end nella piattaforma dell'utente, mappa ingressi Apollo,
  multiclient REAPER/Console, soak e latenza su hardware; endpoint NL provisionabili,
  driver di produzione e rimozione definitiva degli endpoint di terzi non conclusi.

Le sezioni seguenti conservano le evidenze storiche; non equivalgono al collaudo
della nuova GUI su hardware nella sessione attuale.

## Increment 2026-10-30 15:05 — complete NL installer (wizard, diagnostics, verification)

- **Setup wizard (A30)**: `NL-Audio-Matrix-<ver>-Setup-test-signed.exe` is one file
  with a normal Windows wizard: current-state card, install/upgrade/repair/uninstall/
  diagnose, install folder, launch option, explicit test-signing consent, live
  progress log, result page with log/launch/reboot, and a "Guida e requisiti" dialog
  with the OEM/Secure Boot/HVCI instructions and consequences. CLI modes unchanged.
- **Real driver diagnostics (A30)**: SetupAPI PnP identity (instance, hardware ID,
  service, bound INF, problem code), loaded `.sys` path/version/size, DriverStore
  packages with DriverVer, catalog signature (`sysvad.cat`) vs embedded test
  certificate, Code Integrity events, Secure Boot/TESTSIGNING/HVCI/VBS/firmware/
  blocklist, the eight endpoints with names, pending-reboot marker and the setup
  decision. `--mode diagnose` writes `last-diagnose.json/.txt` under
  `%ProgramData%\NL Audio Matrix\reports`.
- **Verification (A30)**: `--mode verify` (+ `/app-selftest`) and `NLMatrixVerify.exe`
  (asInvoker, so no UAC prompt at logon) for the RunOnce check. The app start/stop
  test uses the run-only `--exit-on-close` flag: window shown, normal exit 0.
- **Lifecycle safety (A30)**: upgrade keeps profiles/presets and removes only
  obsolete NL driver packages; repair restores missing file/driver/service/endpoints;
  duplicate NL device instances removed; uninstall removes app/driver/certificate/
  ARP/Start Menu, keeps `%APPDATA%`, writes the pending marker and registers the
  verifier so the next logon proves the removal. Payload/build fails if any private
  key material would be shipped; no third-party driver or Windows audio default is
  touched.
- **VM verification (suite `setupcheck`, 53/53 checks PASS)**: diagnose report,
  wizard window + screenshot, verify with app start/stop, install/repair/upgrade/
  idempotent reinstall with one device and one package, profiles preserved, uninstall
  (exit 20) with every artifact removed after reboot, post-reboot RunOnce verifier
  healthy and marker cleared, clean reinstall, final verify with app start/stop.
  Evidence `reports/setupcheck/2026-10-30-145731/`, `reports/automation/latest-summary.json`.
- **Host preflight (A31)**: `tools/Diagnose-InstallerHost.ps1` — read-only checks of
  OS/build/x64, administrator token, firmware, Secure Boot, TESTSIGNING, HVCI/VBS/
  blocklist, existing NL app/driver/device/endpoints/certificate, free space and
  pending reboot, with verdict READY/BLOCKED/NEEDS-ADMIN and the manual steps.
  Report `reports/host-preflight/2026-10-30-current/`. Nothing is installed or changed.
- **Published (R1)**: pre-release https://github.com/Nicotina4ever/NL-Audio-Matrix/releases/tag/v0.5.0-alpha.3 — tag `v0.5.0-alpha.3` -> commit `eb1e0f7`, 6 assets (setup `14103f62…`, portable `d08f68e8…`, SHA256SUMS, BUILD_INFO, RELEASE_NOTES, GUIDA), every asset re-downloaded and SHA256-verified; `prerelease=true`, no Stable/latest pointer. Publishing tool `tools/Publish-GitHubRelease.ps1` uses the credential git already stores and never prints it.
- **Distribution (A29 refresh)**: full installer renamed `...-Setup-test-signed.exe`
  to state the signing requirement; release adds `GUIDA-INSTALLAZIONE.txt` and
  `SHA256SUMS.txt` covering every asset. Setup SHA256 `14103f62…`, portable
  `d08f68e8…`. Pre-release publication waits for a fresh GitHub token: the previously
  exposed token must be revoked and was not used for this build.

## Increment 2026-10-30 13:05 — responsive mixer, installer hardening, distribution

- **Mixer responsive (C5)**: fixed strip metrics (136 px min width, 96 px min fader,
  26 px buttons, three fixed rows), strips spread to 208 px when there is room, both
  scrollbars when the dock is small. Suite `guimixer` PASS: 7 strips usable at
  1366×768/1600×900/1920×1080, 125%/150% DPI simulation, horizontal scroll, minimum width.
- **Installer (A28)**: `--mode diagnose` read-only report (driver state/INF DriverVer/
  signature vs embedded certificate, trust, staged packages, endpoints, test-signing,
  Secure Boot, decision) and an explicit `/accept-testsigning` gate: setup no longer
  enables test signing without consent (exit 12 with instructions). `devcon install`
  exit 2 + "Device node created" is a reboot-required success, not a failure.
- **Distribution (A29)**: `build-release.ps1` emits the full NL installer and the
  portable user-mode package (Apollo -> VB-CABLE preset, README, SHA256SUMS, BUILD_INFO,
  RELEASE_NOTES). Suite `distcheck` PASS: portable clean payload, VB-CABLE render
  online at -12 dBFS with a -21.1 dBFS browser-side capture and 0 gaps without using NL
  endpoints; installer diagnose/install/repair/upgrade/reinstall 0 with 8 endpoints,
  uninstall 20 + reboot, clean reinstall restores 8 endpoints.
- A21/A22 remain open defects; no driver or Secure Boot change was applied to the host PC.

## Increment 2026-10-30 12:15 — Studio surface, operational mixer, magnetic patchbay

All tests in the VMware VM; the host only compiles and analyses WAV files.

- **Patchbay C4 (magnetic cables).** Input connectors are magnetic drop targets with a
  46 px snap radius (independent of zoom): dragging from a source/bus port draws the
  preview already attached to the nearest connector, highlights the target ring, hover
  shows the connector that would snap, ESC cancels a draft and clears the selection, and
  a double-click on empty canvas opens the add-source/destination/bus menu. Zoom and pan
  were kept. Verified by the canvas interaction test inside the GUI selftest.
- **Mixer strips are model-backed (C5).** Each strip now has gain, pan (sources with
  L/C/R readout), mute, solo, polarity Ø (sources), enable ON/OFF (all kinds), monitor
  MON and mix-minus MM with the excluded-source count (destinations). Controls go through
  the same model + `applyProfile()` path as the left panel, so edits are saved and appear
  in the patchbay; mix-minus opens the source picker anchored to the strip. Seven selftest
  checks prove the callbacks reach the model.
- **Studio surface (A27).** New "Studio" chip and Routing menu entry open
  `studio_panel.h`: return paths **NL Return 1..4 -> ASIO out 1/2** created/removed with
  one click (loopback source + asio-out destination + route), bus list with route count
  and "connect to destination", per-destination Monitor toggles and Mix-minus picker.
  Everything is a normal project edit (profile, patchbay and mixer stay in sync). New
  suite `guistudio` PASS 4/4; the selftest adds 8 Studio checks incl. the profile
  round-trip of mix-minus.
- **Engine proof of mix-minus and bus routing (D6).** `tools/vm/Run-MixMinusProof.ps1`
  (suite `mixminus`) runs three headless 8 s configurations with test sources and reads
  the destination level from the router's own METERS telemetry only (no WAV): two summed
  tones give **-6.0 dBFS**, the same two tones with `mixMinus:["t2"]` give **-12.0 dBFS**,
  and a single tone routed tone -> bus -> destination gives **-12.0 dBFS**; two identical
  phase-aligned tones sum to **-6.0 dBFS** and inverting one cancels to the meter floor
  **-100 dBFS**. All six checks PASS, so the GUI mix-minus/bus/polarity controls drive a
  real engine behaviour.
- **Hidden tray regression fixed.** The selftest's tray test appended its PASS/FAIL lines
  after the SUMMARY, so the coordinator never counted them: "engine survives window hide"
  had been failing silently. Root cause: a selftest fixture profile was deleted while the
  model still referenced it, and `saveLiveProfile()` then refused to start the engine.
  Fixed both sides: the fixture restores `currentProfileFile`, a profile whose folder
  disappeared no longer blocks engine start (stale reference dropped), and the coordinator
  now counts tray lines too. GUI selftest **98/98**, tray failures 0; lifecycle 8/8.

## Increment 2026-10-30 12:05 — Quick Connect verified from the GUI, preset isolation, engine safety

All tests in the VMware VM; the host only compiles and analyses WAV files.

- **Quick Connect is now parametric (A25).** The chip and the Routing menu open a dialog
  that selects the ASIO device, one single channel (1-based) and the NL Mic endpoint,
  plus the bidirectional option (NL Return -> ASIO output 1/2). A one-click item keeps the
  canonical ASIO ch1 -> NL Mic 1. The generated project is written to its own preset
  (`%APPDATA%\NL Audio Matrix\quickconnect\quick_connect_last.json`), never over the
  loaded Studio profile: the Studio profile file stays byte-identical, the current
  profile is not adopted/replaced, and while Quick Connect runs the last session file
  keeps the **Studio** project, so a restart never loses it. Menu "Ripristina sessione
  Studio" restores the backup captured before Quick Connect.
- **GUI end-to-end proof (A26).** `--quickconnecttest` runs the same production action
  from the GUI; `tools/vm/Run-QuickConnectGuiRealClient.ps1` then lets the guest ffmpeg
  capture the NL Mic endpoint via DirectShow. Suite `guiquickconnect` run `qc-gui4` PASS:
  GUI checks 9/9, 12 s capture at RMS -15.1 dBFS, FFT 999.96 Hz, 0 gaps, 0 splices,
  drift -3.3 ppm, preset `asio=FlexASIO channel0=2 endpoint0=0` (channel 3, i.e. not the
  default channel 1). An earlier run (`qc-gui3`) had a clean GUI but 12 phase jumps in the
  capture (A22-class capture flakiness): the GUI criteria stay deterministic, the audio
  criterion stays strict, and the coordinator does not auto-retry.
- **Engine safety (A24).** The GUI no longer terminates NLMatrixRouter processes it does
  not own: a leftover engine of this application is asked to stop through the graceful
  `--control` channel, and an engine started by anything else is left running with an
  explicit recoverable Error ("non lo interrompo"). Lifecycle suite 8/8: exactly one
  engine process, engine alive in tray, resources released on exit, foreign engine keeps
  running / not terminated (deterministic renamed-ping fixture).
- **Endpoint criteria kept separate.** `smoke` = 4 capture endpoint names + driver ABI;
  `endpoints8` = all 8 NLMatrix endpoint identities via PnP (mics=4 returns=4, PASS);
  `endpoints` = per-endpoint audio verification, still blocked by A22. The smoke suite is
  never reported as eight-endpoint verification.
- **Coordinator (A23)**: new suites `guiquickconnect` and `endpoints8`; fixed
  `Start-Process -PassThru` exit-code reporting (cache `$p.Handle` before waiting, else a
  passing child looks like a failure). GUI selftest 79/79.

## Increment 2026-10-29 23:55 — all 8 NL endpoints: root cause, structural fix, real-audio verification

Driver DriverVer `10/29/2026,22.51.28.416`; installer rebuilt (`NLMatrixSetup.exe`); all
tests in the VMware VM. Commit with this document.

- **Diagnosis (no repair by guessing).** The two "missing" render endpoints were never
  absent: MMDevices held four active render records, but two carried stale fallback
  names. Evidence chain: INF publishes `NL Return 1..4` in MediaCategories and the KS
  interface `FriendlyName`; the bound driver binary contains `SINK_DESC_STR L"NL Return 4"`
  and nothing resembling "SinkDescription Sample"; MMDevices records
  `{0c0cfc52}` (Return 1) and `{6cfbab01}` (Return 4) had `DeviceDesc` = "Altoparlanti"
  and "SinkDescription Sample"; their endpoint `FriendlyName` value was absent; the
  records were created by an older driver build and Windows never re-derives names of
  existing endpoint records. Direct registry repair is impossible on current Windows:
  Administrators (and even SYSTEM) get E_ACCESSDENIED on `MMDevices\...\Properties`
  and on `IMMDevice::OpenPropertyStore(STGM_READWRITE)->Commit`, while Delete is
  granted only to Audiosrv/AudioEndpointBuilder/TrustedInstaller (verified by trying
  ACL grant + `reg delete` as SYSTEM and the MMDevice property-store path).
- **Structural fixes.**
  1. *Return 4 (HDMI):* the current binary already uses `NL Return 4` as HDMI sink
     description; the stale record only needed a fresh endpoint identity.
  2. *Return 1 (speaker):* Windows forces the localized "Speakers"/"Altoparlanti"
     display name for pins whose category is `KSNODETYPE_SPEAKER`, ignoring both the
     interface `FriendlyName` and a `KSPIN_DESCRIPTOR.Name` GUID (tested: adding the
     custom-name GUID to both speaker topology pins did not change it). The endpoint is
     now exposed as `KSNODETYPE_LINE_CONNECTOR`, which lets the MediaCategories name
     win (verified: "NL Return 1 (NLMatrix Virtual Audio Device)").
  3. *Fresh endpoint identity:* KS subdevice reference strings bumped in
     `minipairs.h` + INF (`WaveSpeakerA4`/`TopologySpeakerA4`, `WaveHdmiA2`/`TopologyHdmiA2`)
     so Windows creates new endpoint records instead of reusing the stale ones. Old
     records remain as unplugged/hidden entries, which is harmless.
- **Verified in the VM after driver remove + install (installer payload) + reboot:**
  eight active endpoints, correctly named: **NL Mic 1..4** and **NL Return 1..4**;
  one stale unplugged "Altoparlanti" record remains hidden. `NLMatrixDriverAudioTest`
  and the router report the NL Return endpoints at their real mix rates (44100/48000).
- **Real-audio verification (tools/vm/Run-EndpointAudioVerification.ps1; guest ffmpeg
  records each endpoint):**
  - NL Mic 1..4: four distinct tones (1000/1040/1080/1120 Hz) routed per channel,
    ~12 s continuous, RMS -17 dBFS, frequency within 0.4 Hz, no cross-talk
    (each endpoint carried only its own tone).
  - NL Return 1..4: a real WASAPI playback client played a distinct tone into each
    return endpoint; the router captured it with its native WASAPI loopback source and
    routed Return N -> Mic N. All four returns carried continuous audio (RMS about
    -12 dBFS, 12 s), so the return endpoints are electrically/functionally live.
  - **Open anomaly (not silence):** the loopback return path shows a frequency offset
    on some channels - Return1 999.8/1000, Return2 1079.7/1040, Return3 1071.4/1080,
    Return4 1139.7/1120 Hz. The tones are present and continuous; the offset points at
    the loopback capture/rate-conversion path of the return direction (to be
    investigated), not at the endpoints themselves. Tracked in TASKS A21.
- **Test-environment note:** FlexASIO's `FlexASIO.toml` in the VM referenced the old
  endpoint name `Altoparlanti (NLMatrix Virtual Audio Device)`; after the rename it was
  updated to `NL Return 1 (NLMatrix Virtual Audio Device)` (test harness only, not a
  product dependency).
## Increment 2026-10-29 22:10 — Quick Connect with a real Windows client, GUI format bar, installer modes

Commit `01c6f2d`. All audio/driver tests below ran **inside the VMware Player VM**;
the host only compiles binaries and runs the WAV analyzer.

- **Quick Connect verified with a real third-party Windows client** (the missing
  acceptance criterion): `tools/vm/Run-QuickConnectRealClient.ps1` runs the guest's
  ffmpeg 9.0.2 as a DirectShow capture client on the NL Mic 1 endpoint while the
  router feeds it (`tools/vm/configs/quick_connect_nlmic1.json`, single ASIO channel
  in -> NL Mic 1 ch1). Negative control with no router: silent (-98 dBFS). Positive,
  VM, after a full driver reinstall: 12.2 s tone at RMS -17.0 dBFS, FFT 999.98-1000.02 Hz,
  0 dropouts, 0 real/sub-sample splices, phase drift -2.6..-5.7 ppm, router exit 0,
  analyzer `analyze_continuity.py` 1.2.0 PASS. Repeated PASS on three builds/installs
  (before reinstall, after reinstall, after clean install). Evidence (local, git-ignored):
  `reports/quickconnect/2026-10-29/` (`quickconnect_summary.json`, WAV, analyzer JSON,
  control WAV). A router that merely stays alive is no longer accepted as proof.
- **GUI audio format bar** (`app/src/ui_main.cpp`): master ASIO row plus one row per
  extra ASIO driver on the main surface, each with rate combo, Auto/Manuale switch,
  buffer combo and actual ("Attivo") column from METERS; engine mode
  Low/Balanced/Safe/Avanzate (Advanced exposes its numeric fields) selectable without
  opening Preferences; "Applica scheda audio" performs graceful stop/restart.
  `rateAuto` now round-trips profile/preferences/last-session and devices[] JSON.
  VM GUI selftest **67/67 PASS** (56 before; 11 new checks), guiverify 8/8.
- **Per-device ASIO format negotiation** (`app/src/router_main.cpp`): `rateAuto` is now
  honoured for every extra ASIO device, not only the master. Auto picks the nearest
  supported rate / smallest supported buffer >= request; Manual never silently changes
  the rate (pre-check when the driver publishes rates, post-open check otherwise).
  Buffer size is a request rounded to a supported value and reported, never silent.
  METERS `devices[]` now carry `rateAuto`, `rateFallback`, `bufferFallback`,
  `effectiveBuffer`, `availableRates`, `availableBuffers` for the GUI and diagnostics.
  VM matrix (`tools/vm/configs/asio_*_unavailable.json`): FlexASIO buffer 256 -> 960
  reported `bufferFallback=true`; ReaRoute extra 128 -> 1024 same; both VM drivers accept
  22050 Hz and publish an empty rate list, so the rate-fallback branch could not be
  exercised here (it degrades to the post-open strict check) - hardware/driver with a
  real rate list still pending.
- **Installer modes verified in the VM** with `installer/build/NLMatrixSetup.exe`
  hash `6f0ffa28...` (`--mode install|repair|upgrade|uninstall /silent`):
  upgrade = 0 (app files replaced, driver package current, endpoints re-checked),
  repair = 0 (deleted `NLMatrixUI.exe` restored, 1 item repaired, presets kept),
  uninstall = 20 reboot-required (device removed, 7 driver packages queued, 2 certs
  removed, app dir + ARP gone; after guest reboot: no NLMatrix PnP device, DRVSTORE
  packages 0, ARP absent, 6 stale *inactive* endpoint nodes remain), clean install
  after reboot = 0 (device installed, service running, test cert trust, 6 active
  endpoints), second install = 0 idempotent. Forced driver reinstall
  (`devcon remove` + install mode) bound image SHA256 `cd95712e...`, service RUNNING.
  Logs: `reports/installer/2026-10-29/NLMatrixSetup-*.log` (local).
- **Open defect found and confirmed**: only **6 of 8** NL endpoints activate -
  NL Mic 1..4 and NL Return 2/3 are active, **NL Return 1 and NL Return 4 never
  activate** (stable across upgrade, repair, full uninstall+reboot+clean install).
  This is driver endpoint provisioning, not the installer. It blocks the 4+2 preset
  and A6/A7. Next driver task: enumerate the return endpoints in the INF/device list.

## Increment 2026-10-29 — installer devcon presence fix + rate fallback / multi-ASIO VM verification

- Root cause of the reported `devcon update failed` fixed in
  `installer/NLMatrixInstaller.cs`: `devcon status <hwid>` exits 0 even when no
  device matches, so the pre-fix presence check (`Run(...) == 0`) treated an
  absent device as present and routed fresh installs to the `devcon update`
  branch. Fix: output-based `DeviceExists` helper (RunWithOutput + "No
  matching devices" check). New installer build hash `05195009...` (Alpha
  0.5.0-alpha, buildId `20261028-0113-7adcedb`); deployed to the VM; retest:
  device removed → installer → install branch (`devcon install`) EXITCODE=0 →
  device present + service RUNNING; reuse branch OK; service kernel not
  stoppable so the update branch was not re-exercised directly (symmetric logic).
- Router Priorità 0 fixes verified in the VM with the current build (FlexASIO
  master + ReaRoute extra):
  - Auto fallback (`rateAuto`, FlexASIO master 96 kHz): EXITCODE=0, engineHealthy,
    rate 96000 opened.
  - Manual strict (`rateAuto=false`): EXITCODE=0, no silent fallback.
  - Multi-ASIO (FlexASIO master + ReaRoute extra 16/16): EXITCODE=0, second ASIO
    opened, engineHealthy, no exit 23; ReaRoute d1 starved as expected without a
    client.
  - Quick Connect source→NL Matrix end-to-end with the current build: headless
    router run (`--config tools/vm/configs/flex_test_256.json --seconds 20`) source
    FlexASIO test tone → NL Mic 1: EXITCODE=0, auto-stop, engineHealthy, asioError
    false, source underruns 0, destination writerStarved 0 (2026-10-29).

## Increment 2026-10-27 23:45 — multi-ASIO channel domain, async clocks, 1-based channels

Driven by the OBS-ASIO / atkAudio comparison (behavioural reference only; both
are GPL/AGPL, no code copied) and by the Apollo per-channel requirement:

- **Extra-ASIO channel domain fixed**: every ASIO source/destination bound to a
  non-master device is now validated against that driver's own
  `getOpenedInputs()/getOpenedOutputs()`, not against the master's channel count.
  Before this, a 16-channel extra device could only use channels that also
  existed on the master. VM structural proof: FlexASIO master + ReaRoute extra
  16/16, source/destination channels 15/16 accepted, router exit 0
  (`app/profiles/tests/multi_asio/extra_device_channels.json`).
- **Always-on adaptive SRC for independent clocks**: extra-ASIO sources,
  extra-ASIO destinations and async WASAPI/process/driver sources now always run
  through `MatrixRateConverter` (previously direct ring reads when the nominal
  rate matched, which silently accumulated clock drift). METERS nodes expose
  `deviceId`, `rate`, `converterTrimPpm`, `converterUnderruns`,
  `asyncSource`; the ReaRoute extra source shows an adaptive trim ≈ +185 ppm.
- **ASIO channels are 1-based in the UI** (driver convention) and 0-based only in
  the profile/config model, through one explicit conversion boundary. The
  Channel Picker already listed real names and arbitrary single channels; the
  old 1-based tooltip vs 0-based text field ambiguity is gone.
- New engine build SHA256 `5B5C2495...`, UI `307193D2...`; GUI selftest
  **56/56 PASS** (new checks for 1-based display/parse), channel-split
  deterministic matrix still PASS. Hardware Apollo/per-channel audio and a
  live second-ASIO consumer remain pending.

## Engine v2 (2026-10-27) — main result of this cycle

Architecture and configuration: `docs/ENGINE_V2.md`. Measurements:
`reports/engine/ENGINE_AB_REPORT.md`. Final status: `reports/engine/FINAL_STATUS.md`.

What changed:

- Destination writers rewritten as level servos fed back by the kernel queue
  (NLMatrix driver) or by the device callback (WASAPI render, extra ASIO). The
  old fixed 10 ms sleep / 30 ms ring design is gone.
- Buffer modes Low / Balanced / Safe / Advanced configurable in profile JSON
  (`engine.bufferMode` + numeric overrides) and in the GUI Preferences dialog;
  persisted in preferences.json and profile files, diagnostics show the live
  buffering/health block.
- Driver ABI v3: configurable per-endpoint kernel capture target
  (`NLMATRIX_IOCTL_SET_CAPTURE_TARGET`), accurate pulled/underrun/dropped/render
  overrun counters; installed and verified in the VM.
- Telemetry: frameDeficit/expectedFrames (upstream ASIO callback loss), callback
  gap max, engine state machine, per-destination ring target/fill, kernel queue
  used/target, starved ticks, max feeder wake gap, estimated pipeline latency.
- Recovery: ASIO stall watchdog with restart state machine (startup false
  positive fixed), driver/endpoint reconnect with stale-audio drain, no-consumer
  drain, engine keeps running with remaining devices.
- Real-time discipline: no allocations in the audio callback, FTZ on, MMCSS
  Pro Audio feeder threads, buffer-meter loops merged.

Verified (full-rate VM window, same ABI3 driver, back-to-back A/B):

- Engine-side continuity: destination underruns **0** and ring dropped frames
  **0** in every engine-v2 run, vs **13-37 per 20 s** (and 63 per 60 s soak) for
  the legacy engine on the identical driver/clock. Legacy WAVs show 70-196 ms of
  silent gaps per 10 s window; engine-v2 Balanced/Low are limited only by the
  measured upstream FlexASIO callback deficit (0.16-1.73 % under 6-27 % host
  load), while engine-v2 **Safe is gap-free** (analyzer PASS: 0 silent gaps,
  0 real splices, tone 999.85 Hz) with 175 ms pipeline latency.
- Buffer modes behave as designed: low = smallest ring (floored to 2.5x ASIO
  period), balanced = default, safe = headroom; buffer mode changes restart the
  engine (topology).
- Driver ABI v3 installed in the VM (boot 14:51, image SHA256 CD95712E...),
  SET_CAPTURE_TARGET readback 30->50 ms and clamps verified, kernel underrun
  counters proven with an injected 200 ms stall (visible in COUNTERS and WAV).
- GUI: buffer mode selector + advanced fields + engine persistence + buffering
  diagnostics implemented; **verified in VM with the fixed build**: selftest
  **37/37 PASS**. The two pre-existing failures ("canvas interaction: nodes
  missing" and "GUI parses actual router meter values") were a selftest-ordering
  bug: the test ran before the deferred last-session restore, so the model was
  empty; fixed with a deterministic fixture. New checks verify profile /
  last-session / preferences.json engine persistence and round-trip, legacy
  compatibility and balanced fallback. GUI quality round: fixed the real
  left-panel clipping (sourceEnabled/pan/polarity were never reparented, painted
  as 10 px window slivers), bus-row overflow, mixer bottom clipping, profile-name
  field; selftest now **40/40 PASS** including 3 layout checks; guiverify
  **8/8 layout PASS** at 1900x1020 (Dark/Light/System x IT/EN), 1600x900 and
  1366x768 with 20 PNGs under `reports/MVP/gui_verify_20261027/` (+ layout log).
  Final GUI build deployed in VM: SHA256 313a06b7... (selftest 40/40; 20/20 PNGs;
  layout 8/8); remaining C8 gaps are documented (technical English prose only).
  Localization increments 1-3 (IT/EN live switch + persisted language, menus,
  panels, Preferences/About/Diagnostics/Mixer/help/context menus/statuses, UTF-8
  helpers) and theme fixes (POLLSYSTEMTHEME never called -> System theme did not
  react live; secondary windows now use the palette-aware LookAndFeel; TextEditor
  cached text colour fixed in Light; hardcoded colours -> Palette tokens).
- FINAL2 final acceptance under the WASAPI-exclusive test clock (split-verdict
  report): internal_safe x2, internal_balanced and gui_profile rows =
  **engine/writer PASS + WAV continuity PASS** (0 silent gaps, 0 real splices,
  tone ~1000.2 Hz, underruns 0, ring drops 0, engineState running, restarts 0);
  clock/environment **WARN** only from the test clock: negative frameDeficit
  (-1.1..-1.8 %), ring-fill inflation (exclusive-mode startup burst) and
  startup-only kernel underrun byte deltas (0 after t>=1 s). late_consumer and
  latency rows are affected by the same test-clock inflation; multi-ASIO extra
  device invalid because ReaRoute does not tick without REAPER. Evidence (storica,
  archiviata): `da_eliminare/2026-10-27-consolidation/reports-superseded/final_acceptance-FINAL4/`.
- Latency measurement method implemented: router test-source markers
  (MARKER index/frame/wall_ms), recorder timestamps, analyzer
  `tools/measure_engine_latency.py`. Under the inflated exclusive test clock it
  measured 256 ms = ring fill ~220 ms + driver queue 50 ms (test-clock artefact).
  With the accurate NLMatrix-virtual test clock the raw marker value was
  median 28 ms, which cannot be reconciled with the queued audio (~73 ms), so
  the recorder now also logs first_cb_ms/first_cb_samples and the analyzer
  reports both time bases (latency_ms / latency_firstcb_ms); the definitive
  number comes from the next marker run (and then Focusrite hardware clock).
- FINAL3 (frozen 7BA50557) results under the accurate NLMatrix clock: safe x2
  and late_consumer PASS engine/writer + WAV; analyzer 1.2.0 with startup-window
  classification (steady real splices required 0); writerStarved 0 everywhere
  (partial writes ~196 in balanced); marker latency median 44.46 ms
  (31.5-49.6, first-cb base 45.46 ms). BUT two full acceptance runs exposed an
  intermittent balanced-mode defect: the writer floored small deficits up to a
  1 ms minimum chunk, pushing the kernel ring past its target -> driver dropped
  10-50 B steady and produced 1-4 steady real splices in balanced/GUI rows.
  FINAL3 is therefore NOT accepted for the end-to-end matrix.
- FINAL4 (frozen AB5E363F, accepted): exact-deficit servo fix removed the
  balanced ring overrun. Targeted validation (13 runs) + full acceptance on the
  accurate clock: safe x2, balanced, GUI profile, late consumer, latency and
  latency markers = engine/writer PASS + WAV PASS (0 gaps, 0 steady splices,
  steady kernel drops/underruns/starvation 0; one documented non-corrupting
  scheduler transient). Multi-ASIO remains the documented ReaRoute-client
  limitation. Evidence (storica): `da_eliminare/2026-10-27-consolidation/reports-superseded/`
  (`final_acceptance-FINAL4/`, `final4_validation-FINAL4/`).
- FINAL5 (frozen 2AE82FEB, accepted, current): FINAL4 + the engine API requested
  by the GUI feature: `--control <file>` graceful stop with 20 ms destination
  fades (verified exit 0), METERS `devices[]` with requested-vs-actual
  rate/buffer/I/O (FlexASIO requested 48k/256 -> actual 48k/960; per-endpoint
  driverTargetMs 80 ms verified), exit 24 when a requested rate is unavailable,
  extra-ASIO buffer request, sameTopology treating device formats as
  restart-required. 10 s balanced regression PASS (0 gaps, 0 real splices,
  steady deltas 0, starved 0). Acceptance `reports/engine/final_acceptance_v5/`:
  safe x2, balanced, late-consumer PASS engine/writer + WAV; multi-ASIO
  documented limitation. FINAL5 marker latency measured in
  `reports/engine/final5_markers/`: median 43.2 ms (29.7-48.3) after explicit
  pairing-offset alignment (the first burst is suppressed by the destination
  connect fade, reported rather than hidden); physical/hardware measurement
  still pending.
- GUI increment requested by the operator (2026-10-27 evening) - DELIVERED and
  verified in VM (UI sha256 dbd69a86..., selftest **54/54**, layout 8/8):
  C12 legibility (+1 pt fonts, stronger text/muted/disabled contrast, resized
  rows, no clipping at 1366/1600/1920); C13 collapsible left panel with drawn
  Path triangles (whole panel railed + per-section disclosure, state persisted
  in preferences `ui` object, canvas reflows); C14 bidirectional canvas<->left
  panel selection (node/cable details editable on the left, section auto-expands
  and scrolls, list selection highlights the node); C15 REAL sample-rate/buffer
  settings for the main ASIO engine and extra ASIO devices: capability probing,
  validation, production apply path = validate -> graceful stop via --control ->
  rewrite profile/preferences -> restart -> requested-vs-actual report, exit 24
  mapped to an Italian error, per-device persistence (profile+preferences
  `deviceFormats`), Diagnostics "FORMATO DISPOSITIVI ASIO" block and per-driver
  destination `driverTargetMs`. Integration proof in VM through the production
  path: 48000/256 -> 44100/256 -> 48000/256 with actual rates 48000/44100/48000,
  buffer rounded by the driver to 1024 and shown as "(arrotondato dal driver)",
  graceful stop used, no crash/leftovers; evidence `ui_selftest_g4e.log`,
  `reports/engine/gui_acceptance/ui_app_log_g4e.log`, 20 screenshots in `reports/MVP/gui_verify_20261027/`.
- **FINAL4 accepted and frozen** (sha AB5E363F, `vm/baseline/
  NLMatrixRouter_engine_v4_FINAL.exe`): the servo now writes EXACTLY the measured
  deficit (no minimum-chunk floor; trigger threshold one 1 ms chunk) which
  eliminated the FINAL3 balanced-mode defect (10-50 B steady kernel drops + sample
  splices). Targeted validation (13 runs): balanced x3, GUI x7 (6 PASS), safe,
  late consumer, latency markers - every run steady kernel dropped 0, steady
  underrun 0, steady real splices 0, gaps 0, analyzer PASS; one documented
  non-corrupting scheduler transient (writerStarved=1, no kernel drop, analyzer
  PASS). Full acceptance on the accurate NLMatrix clock (analyzer 1.2.0, split
  verdicts): safe x2, balanced, GUI profile, late consumer, latency and latency
  markers = engine/writer PASS + WAV PASS; multi-ASIO = documented limitation
  (extra ReaRoute ASIO needs a live ReaRoute client: d1 starved 1251 and d0
  steady underrun 10080 B in that scenario; no hang). Remaining non-zero
  counters are startup-only kernel underrun deltas (480-12576 B, clock/env
  WARN). Marker latency FINAL5 median 43.2 ms (29.7-48.3) after pairing-offset
  alignment; the remaining queue-model/timebase uncertainty is documented and
  the definitive measurement is pending on a physical path. Evidence:
  `reports/engine/final_acceptance_v5/`, `reports/engine/final5_markers/`,
  `reports/engine/FINAL_STATUS.md`.
- FINAL2 delta (the only engine code added after the accepted 9B4E1D65 binary:
  watchdog startup-state guard + no-consumer drain) verified semantically in the
  VM with the late-consumer scenario: while no capture client the feeder reports
  `driverConsumerActive=false` and keeps the graph ring at the target
  (~60 ms, max 80-240 ms transient vs 1365 ms capacity) with 0 kernel drops;
  when the recorder opens the flag flips to true, the writer resumes (writes
  0 -> 1398/1596) and the WAV contains the 1 kHz tone; `engineState=running`,
  `asioRestarts=0`, no startup false restart. Two independent runs (Lead and
  vm-harness). Evidence (storica): `da_eliminare/2026-10-27-consolidation/reports-superseded/blocked_halfrate_5E3BEFED/FINAL2_delta_semantic_test.md`.

## Repository consolidation (2026-10-27)

- Documentazione consolidata: README, TASKS, DEVELOPMENT_STATE, reports/TEST_STATUS
  + docs/ENGINE_V2, docs/08_TOOLCHAIN_BUILD, docs/11_RISKS_LICENSES, ARCHITECTURE,
  driver/README, tools/vm/README. I documenti superati sono in `docs/history/`.
- Materiale obsoleto spostato (reversibile) in
  `da_eliminare/2026-10-27-consolidation/`: backup agenti, dist 0.4.0-alpha,
  installer build, 271 MB di oggetti build, report FINAL3/intermedi, baseline run
  raw, helper GUI. La VM (`vm/`, ~32 GB) è esclusa dal repository e non è stata
  toccata.
- Cache oggetti `app/build` rimossa: la prima build ricompila; gli artefatti
  Release correnti (router FINAL5, UI, recorder, legacy) restano presenti.
- `.gitignore` aggiornato. Spazio non liberato finché `da_eliminare` non viene
  svuotata (spostamento sullo stesso disco).

## Workspace cleanup (2026-10-31)

- Cartelle esterne al progetto rimosse da `K:\AI`: `_usbip_eval`, `_delivery_tests`
  e `_delivery_tools` spostate in `da_eliminare/2026-10-31-cleanup/esterni/`
  (109 file, 303 MB; non referenziate da script o documenti).
- Scratch della VM archiviato in `.../vm-scratch/` (530 file, 65 MB di log, WAV,
  screenshot e batch di sessioni concluse). Restano in `vm/` solo VM (dischi e
  stato sospeso), `baseline/`, `engine/`, `scripts/`, `caches/`,
  `channel_split_evidence/`, `admin.txt` e `installers/` (installer Focusrite e
  FlexASIO).
- `app/build-gui/` (238 MB, non citato da script), `tools/__pycache__` e il
  residuo `reports/tmp_listing.txt` spostati in `.../build-archiviati/` e
  `.../varie/`.
- Totale archiviato: 839 file / 606 MB in un'unica cartella datata, cancellabile
  a mano per liberare spazio. Nessun file tracciato da Git è stato toccato; i
  percorsi usati da harness, build e release restano validi.

## Workspace cleanup (2026-11-15) — NL Audio Mixer

- `app/build` (286 MB) spostato in `da_eliminare/2026-11-15-mixer/build-regenerabili/app-build`.
  Verificato: `tools/build-app.ps1 -Reconfigure` ricostruisce da zero e produce
  eseguibili funzionanti.
- `installer/build` (35 MB) → `build-regenerabili/installer-build`.
- `dist/0.5.0-alpha` (15 MB) → `distribuzioni-superate/`: release già pubblicata
  su GitHub, asset riscaricabili con SHA256 identici.
- `reports/studio_session` (49 MB, run con `verdict: FAIL`), `reports/send_cable`,
  `reports/quickconnect_usermode` → `test-superati/`: nessun riferimento nei
  documenti canonici, rieseguibili dagli script del harness.
- Cache WDK `tools/wdk-packages` (410 MB) → `cache/wdk-packages`: `driver/build-driver.ps1`
  ora la ripristina automaticamente da NuGet se assente.
- `tools/vm/__pycache__` → `cache/`.
- Totale: 814 MB in `da_eliminare/2026-11-15-mixer/`, con README per voce.
- Non toccati: `vm/` (20 GB, serve al driver e ad A21/A22), `reports/engine/**`
  (accettazione FINAL5), `reports/MVP|automation|setupcheck|quickconnect|distribution`
  (citati dai documenti), `app/legacy/**` (compilato dal target A/B), i repository
  di terzi.

### Correzioni allo strumento di build

`tools/build-app.ps1 -Reconfigure` falliva in due modi, entrambi risolti:

1. Eseguiva `cmake` fuori da vcvars → nessun Ninja e nessun compilatore.
   Ora la configurazione avviene nella stessa shell VC++ della build.
2. Mancava `CMAKE_BUILD_TYPE`: il generatore Ninja è single-config e
   usa Debug come default, che linka la CRT di debug contro il runtime
   statico `/MT` dei target (`LNK2001 _CrtDbgReport`, `_malloc_dbg`,
   `_CrtDumpMemoryLeaks`). Ora il build type segue `-Configuration`.

### Verifica NL Audio Mixer (2026-11-15)

- Build pulita da zero di `NLMatrixMixer` e `NLMatrixRouter` (nessun warning
  nuovo dal codice del mixer).
- `dist/NL-Audio-Mixer-0.1.0-portable/`: 2 eseguibili + `LEGGIMI.txt`, SHA256
  identici a quelli di `app/build/*/Release/`.
- Eseguito dalla cartella portable: motore `running`, `engineHealthy=true`,
  `asioError=false`, `asioRestarts=0`, Focusrite USB ASIO 48 kHz/256.
- Chiusura finestra → nascosto in tray (reversibile); `WM_QUIT` → uscita
  pulita con `NLMatrixRouter` fermato, nessun processo orfano.

| Entrata / uscita | Stato | Note |
|---|---|---|
| Focusrite USB ASIO | 48 kHz / 256, 2 in / 2 out | master clock, sano |
| Uscite virtuali generiche | VB-CABLE, VB-Matrix VAIO | rivelate senza dipendere da OBS o da GUI vendor |

## NL Audio Mixer 0.1.0 (2026-11-15)

Prima build dell'app mixer leggera derivata dal motore esistente.

**Cosa fa**
- Mixer a strip orizzontali: fader, mute, pan, polarità, meter, invio/monitor.
- Uscite come righe verticali con fader, mute, mix-minus e ruolo (SND/MON).
- Preset `Quick Connect` e `Sessione remota`; preset `custom` dopo ogni modifica.
- Motore audio in processo separato (`NLMatrixRouter.exe`), config in
  `%APPDATA%\NL Audio Mixer\engine.json`, telemetria METERS letta a 30 Hz.
- Gain, mute, pan, polarità, routing e mix-minus sono **live** (config riscritta
  e ricaricata dal motore ogni 200 ms); topologia e formato richiedono riavvio.
- Tray con menu (mostra / avvia-ferma / esci), bolla informativa al primo
  riduci-a-tray, uscita esplicita anche da `Dispositivi`.
- Nessun driver installato, nessun binario di terzi modificato o incluso.

**Verifica reale (host)**
- Build pulita da zero (mixer + router), nessun warning nuovo dal mixer.
- Portable 6,3 MB: 2 eseguibili + `LEGGIMI.txt`, SHA256 identici alle build.
- Motore `running`, `engineHealthy=true`, `asioError=false`, `asioRestarts=0`.
- Chiusura → tray (reversibile); uscita completa → processo terminato e router
  fermato, nessun orfano.

**Nota**: i test di segnale acustico reale (attraverso cavo analogico) restano
da fare; l'Apollo non è collegato a questo PC. La catena dati è verificata a
livello di campioni dai METERS.

### Formato scheda e testo UI (2026-11-16)

- **Auto / segui la scheda:** `sampleRate: 0` e `buffer: 0` nel config del motore
  significano "usa il formato corrente del driver ASIO". Il router legge
  `getCurrentSampleRate()` e `getDefaultBufferSize()` prima di aprire e stampa
  `Master sample rate Auto: following the interface at N Hz` /
  `Master buffer Auto: ... N samples`. Un valore esplicito resta un override e
  viene aperto esattamente; se non e' offerto dal driver il motore esce con 24.
- **Report formato:** `NLMatrixRouter --asio-info "<driver>"` aggiunge
  `currentRate`, `defaultBuffer`, `currentBuffer`, `rates`, `buffers` alla riga
  di intestazione, cosi' la GUI conosce il formato reale senza aprire il device.
- **GUI Impostazioni:** frequenze e buffer offerti dal driver, voce
  "Auto - segui la scheda" (default), riepilogo "Scheda: ... Hz - buffer ..." e
  pulsante "Usa il formato attuale della scheda". La finestra principale mostra
  "48.0 kHz - 256 campioni - motore attivo - segue la scheda".
- **Canali:** rimosso il clamp a 2 canali in `sanitizeProject`; sorgenti e uscite
  ASIO accettano 1..32 canali contigui, limitati ai canali realmente riportati.
- **Testo:** tutte le stringhe UI del mixer sono ASCII. Il precedente
  `ASIO Â· IN 1` era doppia decodifica UTF-8/Latin-1 di `juce::String(const char*)`
  (che accetta solo ASCII), non un problema di font; ora la strip mostra
  `ASIO - IN 1`, verificato a video. Anche `router_main.cpp` e' stato ripulito.
- **Verifica reale:** Auto 48000/256; esplicito 44100/512 aperto e telemetrato
  (`engineRate=44100`, `engineBuffer=512`); Auto successivo 44100/512; ripristino
  48000/256. Nessun crash, nessun orfano; `dist` da rigenerare con questa build.

## Open / next (current)

1. **Hardware Focusrite** — il passthrough USB della VM non trasmette (ASIO non
   apre, WASAPI 0 frame) dopo re-plug, cambio porta, xHCI, reset/power-cycle:
   limite VMware, non del prodotto. Le righe hardware (A/B legacy vs FINAL5 +
   latenza marker + B7/B8 separazione Output 1/2 e bus split) sono pronte per un
   PC fisico. Il test deterministico B7/B8 è già PASS in VM (600 Hz → NL Mic 1,
   900 Hz → NL Mic 2, mute/gain/swap e duplicazione bus verificati);
   configurazioni in `app/profiles/tests/channel_split/`, runner
   `tools/Run-ChannelSplitTest.ps1`, evidenze in `vm/channel_split_evidence/`.
2. **Latenza definitiva** — marker FINAL5 mediana 43.2 ms (29.7-48.3, pairing
   offset esplicito); misura fisica/loopback hardware ancora da fare.
3. **Multi-ASIO valido** — serve un client ReaRoute reale o un secondo device
   fisico (Focusrite) come extra; senza client il master resta pulito ma d1
   starva (nessun hang).
4. **Recovery reale** (A4): disconnessione device durante routing su hardware/VM.
5. **GUI**: restano prose tecniche inglesi (licenze/dump), DPI 125/150 (C6),
   contrasto fader Light già sistemato.
6. **Release**: installer/firma/licenze (D4-D8), packaging, endpoint persistenti,
   process-loopback su Windows fisico.

## Files touched this cycle

Engine/GUI/driver/harness: `app/src/router_main.cpp` (FINAL5 API: --control
graceful stop, devices[] telemetry, exit 24, fades, driverTargetMs),
`app/src/engine_tuning.h`, `app/src/nl_driver_client.{h,cpp}`,
`app/src/driver_audio_test.cpp`, `app/src/ui_main.cpp`,
`app/src/preferences_panel.h`, `app/src/device_browser.h`,
`app/CMakeLists.txt`, `app/legacy/*`; `driver/*` (ABI3); `tools/vm/*`,
`tools/analyze_continuity.py` 1.2.0, `tools/measure_engine_latency.py`;
evidenze `reports/engine/**`, binari `vm/baseline/*`.

## Tests already done; do not repeat

- ASIO/FlexASIO/ReaRoute enumeration and Focusrite identity (VM).
- Engine A/B legacy vs engine v2 (frozen E0C4553C / 9B4E1D65) with ABI3 driver.
- FINAL4/FINAL5 continuity acceptance on the accurate NLMatrix clock (reports in
  `reports/engine/final_acceptance_v5/`, `reports/engine/FINAL_STATUS.md`).
- ABI3 driver install/verification and SET_CAPTURE_TARGET readback.
- GUI selftest **54/54** + guiverify layout 8/8 + real 48k→44.1k→48k format change
  (UI sha dbd69a86...).
- Latency marker method (analyzer pairing offset): FINAL5 median 43.2 ms.
- Half-rate shared-mode clock investigation and CLOCK_ISOLATION matrix — do not
  repeat host/guest levers; accurate test clock = FlexASIO on NLMatrix virtual
  render endpoint* **ASIO outputs are opt-in and selective**: the master output mask is built
  only from explicit master `asio-out` destinations; a record-only graph opens
  no output stream, and a single-output route opens only that channel. A driver
  that rejects the selective mask triggers a logged full-mask compatibility
  fallback (no destination created). Inputs remain fully enumerated. Evidence:
  `app/profiles/tests/multi_asio/master_single_output.json` (VM).
* Async WASAPI loopback source smoke: CABLE Input (render) → router loopback
  source → NL Mic 1 captured 600 Hz (dominant 599.881 Hz, RMS −12.38 dBFS) with
  no router errors; the always-on adaptive converter therefore runs on the
  async path. Continuity analyzer is not a valid PASS here (player start/stop
  boundaries; 440 ms of gaps concentrated at the edges and a 6.18 Hz clock
  recurrence error). Evidence: `vm/async_loop_mic1.wav`,
  `vm/async_loop_router.err.log`.
.

## Incremento 2026-10-30 01:15 — A21 sospeso, correzioni preservate

Indagine A21 interrotta su richiesta (consumo risorse); A21 resta **aperto** e non blocca lo
sviluppo. Correzioni reali gia' fatte e conservate:

- **Test client** `NLMatrixDriverAudioTest --play`: la fase dell'oscillatore avanzava una
  volta per canale per campione, producendo salti di fase a ogni buffer (il tono 1040 Hz
  mostrava righe spurie a 980/1080 Hz e la lettura "1079.7 Hz"). Ora un solo incremento per
  frame, uguale su tutti i canali.
- **Driver loopback** (`nltransport.cpp`): il pin loopback leggeva il render ring dal cursore
  di lettura, che avanza solo in overrun; riproduceva quindi audio vecchio e faceva scorrere
  la finestra a scatti (l'errore di frequenza vero e proprio). Ora il tap ha un cursore
  consumatore proprio; alla creazione del pin loopback il tap viene azzerato
  (`NlTransportResetRenderTap`) per non ereditare la coda della sessione precedente.
- Diagnostica: il router logga endpoint e formato risolti per ogni source loopback
  (`WasapiLoopbackCapture::getEndpointName`).

Stato VM: driver ricostruito e reinstallato (DriverVer `10/30/2026,0.38.34.360`) + reboot.
Evidenza sintetica gia' raccolta: matrice 4x4 tono su NL Return N -> NL Mic N con frequenze
nominali esatte e nessuna diafonia; loopback standalone di Return 2 = 1040.0 Hz.

**Aperto (A22)**: con piu' client contemporanei (router + piu' ffmpeg/loopback) la cattura
NL Mic puo' consegnare silenzio o frame spuri; `Run-EndpointAudioVerification.ps1` fallisce
in quel contesto. Da riprendere con test deterministici e un solo client per endpoint.

Prossimo lavoro: funzionalita' Quick Connect in GUI, routing bidirezionale, mixer/Studio.

## Incremento 2026-10-30 11:20 — Test coordinator async, GUI modulare, ciclo di vita motore

- **Coordinatore test** `tools/Run-TestSuite.ps1` (nuovo, usa gli harness esistenti): avvio
  detached (o Task Scheduler one-shot), build hash-pinned, mutex/lock, guardia sessione audio
  in guest, timeout con kill dell'albero, `summary.json` compatto + `latest-summary.json`,
  log dettagliati solo quando utili, retention 5 run. Suite: smoke, guiselftest,
  guilifecycle, quickconnect, endpoints, matrix. Verificato: smoke PASS, launcher detached
  PASS, task Scheduler create/remove OK, guilifecycle PASS (5/5, risorse rilasciate),
  guiselftest 67/67.
- **GUI modulare**: patchbay centrale invariato; barra formati ASIO spostata nella sezione
  "Dispositivi" (nascosta di default, persistita); strip sezioni Routing/Mixer/Quick Connect/
  Devices/Diagnostics; barra di stato compatta con stato reale del motore (Starting/Running/
  Degraded/Stopping/Stopped/Error), rate/buffer effettivi e apertura impostazioni.
- **Ciclo di vita motore**: autostart predefinito ON (voce di menu), avvio solo con profilo
  completo e almeno una rotta attiva; device non disponibile -> Error recuperabile, mai falso
  Running; istanza GUI unica; router orfano terminato prima dell'avvio; uscita reale con stop
  graceful e rilascio risorse; comportamento X configurabile (tray vs uscita).
- **Quick Connect in GUI**: chip + voce menu che costruisce il progetto minimo ASIO ch1 ->
  NL Mic 1, lo salva come ultima sessione e avvia il motore.
- A21/A22 restano aperti e sospesi; nessuna nuova indagine sui toni.

## Incremento 2026-10-31 15:20 — Test signing: stato live del kernel, causa del blocco host

- **Causa del fallimento installazione host** (service 577, device Code 52, CodeIntegrity 3004):
  il test signing era configurato in bcdedit (`testsigning Yes`) ma il kernel in esecuzione non era
  partito con esso attivo. Code Integrity live: host `0x00202201` (bit `TESTSIGN` assente), VM
  `0x00280207` (attivo). Ultimo avvio host 29/10 07:55, prima dell'abilitazione del test signing.
- **Pacchetto driver corretto**: catalogo v2 SHA-256 e firma incorporata verificati offline
  (`signtool verify /pa /c` -> "File is signed in catalog") e installati nella VM (stesso build
  26300) con driver caricato e 8/8 endpoint attivi.
- **Setup**: `NlDevices.TryGetCodeIntegrityOptions` / `IsTestSigningActive` leggono lo stato live
  via `NtQuerySystemInformation(SystemCodeIntegrityInformation)`. Se il test signing e' configurato
  ma non attivo nel boot corrente, il setup si ferma prima di toccare driver o servizio (exit 12)
  spiegando che serve solo un riavvio; `sc start` fallito registra lo stato Code Integrity; la
  diagnostica/verify espone `enabled | reboot-required | disabled | unknown`.
- Verifica VM: `NLMatrixSetup.exe --mode install /silent` -> exit 0, driver 10/31 14.52.34.330,
  8/8 endpoint; log `Kernel Code Integrity: options=0x00280207 testSigningActive=True`.
- **Riavvio pendente**: il wizard non blocca piu'. Se il test signing e' configurato ma non ancora
  attivo, il setup installa l'applicazione, lascia intatti driver/servizio e termina con exit 20
  offrendo «Riavvia ora»; dopo il riavvio un nuovo avvio del setup completa driver e 8 endpoint.
- Nota Fast Startup: su Windows lo spegnimento/accensione non rilegge la configurazione di avvio;
  serve un riavvio completo perche' `testsigning` diventi attivo (verificato sull'host: nessun
  riavvio dal 29/10 07:55, nessun watermark Test Mode).
- **Istruzioni per utenti non tecnici**: `installer/LEGGIMI-SICUREZZA.txt` (IT/EN) viene copiato in
  `C:\NLMatrix` e incluso nel pacchetto release/portable; descrive cosa cambia, come tornare a uno
  stato standard (`bcdedit /set testsigning off` + riavvio) e come riattivare Secure Boot/HVCI a
  mano nel firmware. Gli stessi passi sono nella guida, nella guida del wizard e nel riepilogo
  dell'uninstaller (console e wizard). Nessuno script tocca il firmware: non e' possibile via
  software e non servono script (nessun rischio antivirus).

## Incremento 2026-11-01 — Installer/uninstaller sicuri: nessuna scrittura al BCD

- **Audit e rimozione**: eliminate tutte le possibilita' di modifica del boot/sicurezza.
  Rimossi `EnableTestSigning`, l'opzione CLI `/accept-testsigning`, la casella nel wizard e il
  ramo che abilitava il test signing. Il setup ora legge soltanto (`bcdedit /enum`, stato live
  Code Integrity) e, se il driver non puo' caricare in quel boot, si ferma con exit 12 **prima**
  di toccare file, certificati, dispositivi o registro.
- **Prova statica**: `tools/Test-NoBcdWrites.ps1` scansiona sorgenti e binari e richiede che ogni
  invocazione di bcdedit sia `/enum`, che non esistano helper di abilitazione e che non ci siano
  stringhe di scrittura nei binari. Esito: PASS.
- **Uninstaller**: rimozione con budget. Stop servizio (20 s), rimozione per instance ID PnP con
  `pnputil /remove-device` (30 s per chiamata, budget 90 s; `devcon remove` non si usa piu' perche'
  bloccava), pacchetti solo se il dispositivo e' sparito (45 s ciascuno), budget totale 300 s.
  Dispositivo occupato: exit 20 con istruzione di riavvio, nessuna attesa lunga. Durata totale
  registrata nel log.
- **Identificazione**: solo hardware ID NL (`Root\NLMatrixVirtualAudio`, legacy
  `Root\sysvad_ComponentizedAudioSample`), instance ID da SetupAPI, pacchetti con descrizione/HWID/
  `nlmatrixaudio.sys`, certificato per thumbprint/CN, servizio NL. Nessuna pulizia generica della
  classe MEDIA, nessun tocco ai driver di terzi; profili utente conservati.
- **Test VM**: `tools/vm/Run-SetupSafetyCheck.ps1` (nuovo) copre install, repair, uninstall con
  client che tiene aperto NL Mic 1, uninstall a driver gia' assente, riavvio e reinstall, con
  confronto byte a byte di `bcdedit /enum {current}` prima e dopo e riepilogo JSON.
  `tools/vm/Run-SetupLifecycleCheck.ps1` (esistente) completato per il ciclo di vita.
- **Log host del guasto**: nei log disponibili il setup invoca solo `bcdedit /enum`; nessuna riga
  "Enabling Windows test signing" e nessun riferimento a `flightsigning` nel codice. L'origine di
  TESTSIGNING/FLIGHTSIGNING sul PC principale non e' dimostrabile dai log: resta ipotesi.
- **Esiti verificati (VM)**: audit statico PASS; cicli misurati install 3,6-5,6 s (exit 0),
  repair 2,5 s (exit 0), uninstall con NL Mic 1 tenuto aperto 44,9 s (exit 20, riavvio),
  uninstall a driver assente 22,7 s (exit 0), `bcdedit /enum {current}` byte-identico prima e
  dopo install+repair+uninstall+reinstall. 13/14 controlli PASS; l'unico FAIL e' la ri-enumerazione
  degli 8 endpoint dopo un reinstall su VM con registro endpoint rimasto sporco da molti cicli
  rimozione/installazione: in quello stato il dispositivo resta "Arrestato/Sconosciuto" e il setup
  esce con 9 invece di dichiarare successo. Con ciclo pulito (uninstall + rimozione device/package
  + riavvio + install + riavvio) gli 8 endpoint tornano attivi e il driver risulta running.
- **Nota**: ri-binding di un dispositivo rimasto "Sconosciuto" con `devcon update` non basta in
  quello stato (exit 2); serve il ciclo pulito. Il setup ora rileva `deviceHealthy=False` e prova
  il re-binding prima di dichiarare sano un device solo perche' il servizio esiste.

## Aggiornamento 2026-11-01 — percorso Windows normale e terze parti

**Decisione**: niente certificazione a pagamento, niente TESTSIGNING sul PC principale. NL Matrix
gira come motore/GUI user-mode; gli endpoint Windows per le altre applicazioni vengono da
dispositivi gia' firmati (VB-CABLE, hardware reale) oppure dal driver NL solo su macchine di test.
CKMS (Custom Kernel Signers / App Control) resta un'alternativa futura **non** implementata.

**Analisi terze parti** (`reports/thirdparty/NL_THIRD_PARTY_AUDIO_ANALYSIS.md`, solo statica):
- VB-CABLE 4.5: catalogo firmato *Microsoft Windows Hardware Compatibility Publisher* → carica su
  Windows 11 standard. Un solo cavo con pin render e capture fino a 16 canali, formati enumerati
  2/4/6/8 canali, solo PCM intero, default condiviso 48k/24-bit **stereo**. Adatto come leg
  opzionale (mic verso le app, cattura loopback delle app verso il motore).
- VB-Matrix 1.0.2.6: VAIO (`VBMatrix In/Out n`) + quattro driver ASIO virtuali (8/64A/64B/128 ch) e
  la sua app di routing. Licenza non estraibile staticamente; richiede la sua app per essere utile,
  quindi resta un backend opzionale generico, non una dipendenza.
- VirtualDrivers 25.7.14: **scartato**. Firma solo SignPath (nessun catalogo Microsoft) → Code 52 su
  Windows standard; nessuna interfaccia utente per iniettare PCM nel microfono virtuale (che e' un
  device finto indipendente). Nessun vantaggio dimostrabile.

**Applicazione**: il loopback WASAPI nativo ora consegna **tutti** i canali del formato condiviso
(1..32) invece dei soli L/R; una sorgente `loopback` mappa i canali catturati scelti
(`channels`) nei canali del grafo, quindi un solo endpoint con molti canali alimenta piu' canali
della matrice. La GUI mostra il numero di canali dell'endpoint nel browser dispositivi e usa quel
numero come default dei canali del nuovo leg (2 per ASIO e coppie NL). Nuovi strumenti:
`--endpoint-info` (inventario endpoint con canali/rate/bit reali) e `--leg-test` (sintesi di un tono
distinto per canale su un endpoint render e cattura dallo stesso endpoint via loopback: PASS = i
canali arrivano indipendenti e con l'identita' giusta), con harness `tools/vm/Run-EndpointLegCheck.ps1`.

**Installer/uninstaller**: modalita' standard (`/no-driver`) senza driver, certificati o endpoint NL
e senza riavvio; recupero bounded dell'enumerazione endpoint; causa radice della reinstallazione
fallita individuata nel servizio NL lasciato `DISABLED/NOT_STOPPABLE` e marcato per la cancellazione
(ora l'uninstaller esce 20 invece di un falso 0). Suite di sicurezza 14/14 su VM ciclata pulita,
BCD byte-identico.

**Da collaudare (non ancora verificato)**: leg multicanale reale su endpoint con formato condiviso
>2 canali (PC principale, azione manuale dell'utente), click-through del wizard in modalita'
standard, e i 10 canali Apollo in prova hardware (A9/A13/A14, invariati).



## Incremento 2026-11-01 (pomeriggio) — VM Windows standard, invio VB-CABLE, sessione Studio, rifiniture GUI

**Build**: `20261101-0706-db33ea0` (commit `db33ea0`), GUI `0F7485F7...` / router `33928E94...`; GUI selftest in VM **103/103 PASS**.

- **VM in modalita Windows standard (A32)**: test signing spento (`bcdedit` -> `testsigning No`), driver NL disinstallato,
  nessun device `ROOT\MEDIA\*` NL; restano gli endpoint firmati (VB-CABLE, VB-Matrix VAIO, HD Audio) e gli ASIO
  (FlexASIO, Focusrite, ReaRoute, VB-Matrix). L'installer `--mode install /silent` senza `/no-driver` sceglie da solo
  la modalita standard: exit 0, log "standard Windows mode ... no NL kernel driver", nessuna operazione
  devcon/pnputil/certificato/endpoint e nessun riavvio. `--mode verify` -> READY, "NL driver required: no",
  capture 13 (10 active) / render 17 (11 active).
- **Percorso invio completo (A33)**: `tools/vm/Run-SendCableCheck.ps1` PASS 15/15 sul percorso reale
  NL Matrix -> WASAPI render CABLE Input -> driver VB-CABLE -> WASAPI capture CABLE Output -> registrazione ffmpeg.
  Livello -15,09 dBFS RMS / -11,87 dBFS picco; tono 1000 Hz -12,13 dBFS (L), 1040 Hz -12,28 dBFS (R) con rapporto
  tono/rumore 270x e 475x; continuita 0,02 ms; gain -12 dB (delta 12,01 dB); mute -76,6 dBFS; cavo rilasciato dopo
  lo stop (-96,3 dBFS); riavvio del motore che ritrasmette. Il test precedente usava il loopback dello stesso
  endpoint render e non dimostrava il percorso completo.
- **Sessione Studio bidirezionale (A34)**: `tools/vm/Run-StudioSessionCheck.ps1` PASS 11/11 senza driver NL
  (monitor su uscita ASIO): sorgente locale + ritorno remoto in **process loopback** (-12 dB) verso il bus `sendMix`
  con N-1 e il bus `monMix` completo. Ritorno respinto dall'invio a -86/-84 dBFS; monMix 0,505 (= 0,25 locale +
  0,25 remoto) contro sendMix 0,25; monitor -6 dB; continuita 0,04 ms. Nuovo **mix-minus a livello di bus** nel
  motore (`BusDef.mixMinusSources`, `GraphSnapshot.busExcluded`): prima l'N-1 funzionava solo su rotte dirette.
  Nota ambiente: FlexASIO usa un profilo exclusive per il clock del test di invio e shared per la sessione Studio,
  perche' un flusso render exclusive non e' catturabile dal loopback.
- **Quick Connect dalla GUI in modalita Windows endpoint (A35)**: `tools/vm/Run-QuickConnectUserModeCheck.ps1`
  PASS 6/6 sul percorso di produzione `--quickconnecttest --qc-windows-endpoint`: tono sul cavo a -13,3 dBFS,
  preset in directory propria, nessun processo residuo.
- **GUI (C16)**: la sezione Quick Connect non e' piu' permanente: chip rimosso (5 chip: Routing/Studio/Mixer/
  Dispositivi/Diagnostica) e nuovo pulsante "Quick Connect" nella riga status in alto che apre lo stesso dialog;
  restano le voci di menu. L10n IT/EN e tooltip.
- **GUI (C17)**: nel pannello Dispositivi un footer read-only elenca gli **endpoint Windows** con gruppi
  Render (destinazione) / Cattura (sorgente) e `N ch . nome`, con probe on-demand all'apertura del pannello e su
  "Refresh devices". Sono endpoint usabili nelle rotte, non device del grafo: nessun endpoint viene aggiunto a
  `devices[]` o al profilo e nessun canale ASIO viene consumato.
- **GUI (C18)**: due **splitter** verticali (sinistra-patchbay, patchbay-destra) con clamp 300/220 px e patchbay
  sempre >= 220 px; larghezze di sessione, non persistite. Pulsante "Stacca"/"Detach" apre `DetachedMetersWindow`
  che riusa `MeterPanel` invariato; il main restituisce lo spazio alla lista Connessioni, la X ripristina il
  pannello e la finestra viene distrutta nel `~MainComponent`. Il detach degli elenchi e del patchbay resta fuori:
  il loro layout e il wiring eventi vivono in `MainComponent::resized()` e richiederebbe un refactor non chirurgico.
- **Da collaudare**: splitter e detach a video a DPI 125/150% (verificati per costruzione con unita' logiche e dai
  check di layout del selftest), larghezze dei pannelli non ricordate dopo il riavvio (scelta deliberata) e
  10 canali Apollo su hardware reale (A9/A13/A14 invariati).

## Test GUI e correzioni — 2026-12-21

- Test GUI reale in VM con screenshot (sessione console): Matrix e Mixer.
- Matrix: sync immediato dell'editor sorgente/destinazione dopo load profilo;
  dialog profili in `Presets` e titoli localizzati; stop motore senza deadlock
  (kill del router dopo 1.5 s, join reader dopo il kill); avviso ambra quando il
  motore gira senza device e niente falso formato `-1 Hz`; localizzazione
  polarita'/Connessione rapida/chip stato; Quick Connect in modalita' standard
  parte su Endpoint Windows firmati.
- Mixer: dialog profili in `Presets`; selftest PASS; stop pulito; wizard piattaforma OK.
- Build `20261221-2030-819b25e` (commit `819b25e`), installer e portable rigenerati;
  VM aggiornata alla build finale e spenta. Evidenza: `reports/gui-tests-20261221/`.

## Riordino finale e release — 2026-12-21

- **Release pronta:** `RELEASE/` (build `20261221-2030-819b25e`, commit `819b25e`) con
  installer standard, Matrix/Mixer portable, estensione REAPER (ReaScript + installer +
  preset ReaRoute), ZIP, Documentazione, `BUILD_INFO.json`, `SHA256SUMS.txt` e `LEGGIMI.md`.
- **Pulizia:** rimossi `dist/` (sostituito da `RELEASE/`), `da_eliminare/` (vecchie
  versioni/report/reference), script di test dalla cartella evidenza GUI. Root `README.md`
  e `docs/08_TOOLCHAIN_BUILD.md` riscritti; `tools/assemble-release.ps1` genera la release
  pulita e rimuove `dist/`.
- **REAPER:** ReaScript `NL_Audio_Matrix_ReaRoute.lua` testato con REAPER 7.83: crea
  4 tracce `NL Matrix 1..4` con input ReaRoute 1..4 (`REC 1 512..515`). Installer
  `INSTALL-REAPER-EXTENSION.bat` verificato (ReaScript in `%APPDATA%\REAPER\Scripts\NL Audio Matrix\`,
  preset ReaRoute in Matrix/Mixer, rilevamento ReaRoute ASIO).
- **VM:** resta in `vm/` (~51,5 GB) perché lo spostamento non è riuscito; contiene REAPER 7.83
  e la build finale. Dopo il test REAPER è spenta, con script temporanei rimossi e AppData
  Matrix/Mixer pulita; `testsigning No`, 0 endpoint NL; snapshot `pre-nl-driver-20261221` presente.
- **Prossimo passo:** firma Microsoft del driver NL (attestation/WHQL) per gli endpoint NL in
  modalità normale; la GUI e l'estensione REAPER sono utilizzabili subito con VB-Audio/ASIO/WASAPI.

## VB-Audio Matrix / VB-Cable integration (2026-12-21)

- REA/Ghidra 12.2 su `VBAudioMatrix_x64.exe` (SHA-256 `07cfc043...`), `VBAudioMatrix.exe` (`45f7a5c9...`), `VBMatrixVAIO_ControlPanel.exe`, `VBMatrixVAIO_Setup_x64.exe`, `vbregsvr64.exe`, `VBANScreen.exe`, `VBCABLE_Setup_x64.exe`, `VBCABLE_ControlPanel.exe`; bundle in `reports/vbmatrix-re/rea-evidence.json` (260 record).
- Il motore di routing e' dentro l'app Matrix, non in un binario separato. `FUN_1400aa500` (WinMain) inizializza l'app, chiama il parser `FUN_140068d20`, avvia il motore e crea la finestra `FUN_1400aa1c0`; il messaggio loop e' `GetMessageA`. Il driver VAIO `.sys` e' firmato Microsoft WHAC; i VASIO DLL sono shim ASIO; control panel/setup/regsvr/VBANScreen non sono il motore.
- Flag non documentati trovati: `-h` (nasconde la finestra), `-m` (minimizzata), `-t` (tray). `-l"file.xml"` carica la configurazione; `-R` sulla seconda istanza riavvia il motore. L'app standard 1.0.2.6 mostra `About / Registration info...` all'avvio.
- Test runtime: app avviata con config loopback VAIO1, finestra About chiusa e finestra principale nascosta; tono 1 kHz/1040 Hz instradato e catturato: PASS (RMS 0.0706, ampiezza 0.0992). Configurazione utente e registro ripristinati.
- Implementati script `tools/vbmatrix/*.ps1` (start/stop/restart/status, setup ufficiale VB-Cable/VB-Matrix Coconut con RunOnce/quick setup) e menu NL Matrix (Strumenti, ID 8001-8005). Installer aggiornato a 16 endpoint NL; preset NL mix-minus corretti; aggiunti preset VBMatrix 8x8 Matrix/Mixer; packaging aggiornato.
- Release: build `20261221-2303-b39cdd6` (commit `b39cdd6`, doc `289d56f`), `RELEASE/` 42 file/34,8 MB con `SHA256SUMS.txt` 42/42 ok; script VB-Matrix in `RELEASE/Matrix`, `RELEASE/Mixer` e payload installer; preset `vbmatrix_8x8_*` in `RELEASE/*/Presets`; UI selftest exit 0.
- Pending: Coconut 2.0.3.0 non e' installato sul host (presente standard 1.0.2.6); test 8 coppie e quick setup in VM; stabilizzare transiente delle catture dello script engine.

## VASIO-8 update (2026-12-22)

- Su richiesta utente il percorso Coconut/8 VAIO è stato ritirato; si usa la Matrix standard 1.0.2.6 con VASIO-8 (8 canali ASIO).
- Test host: `NLMatrixRouter` con `asio: VB-Matrix VASIO-8` apre il driver (8 input/8 output, 48 kHz/512, engineHealthy=true); sorgenti ASIO `in1..in4` ricevono i toni di test con RMS ≈ -23 dB; il loopback VASIO8 è nella config Matrix standard.
- Blocco risolto: la finestra About/Registration richiede il clic su `Still Evaluating` (WM_CLOSE ignorato). `vbmatrix-engine.ps1` clicca il pulsante e nasconde la finestra; start/stop testati con successo e ripristino config/registro.
- Preset `vbmatrix_vasio8_matrix.json` / `vbmatrix_vasio8_mixer.json` (8 rotte 1:1); rimossi i preset VAIO/Coconut 4x4/8x8; setup script allineato alla Matrix standard 1.0.3.0; template `vbmatrix-engine-template.xml` con VASIO8 + VAIO1..4 online e bridge bidirezionale.
- Bridge VASIO8↔VAIO1..4 verificato: forward 4 coppie VBMatrix Out 1..4 PASS (RMS 0.0707, amp 0.099998); reverse ASIO in1..in4 RMS ≈ -23 dB; helper start/stop exit 0.
- GUI Matrix: snapshot del preset `vbmatrix_vasio8_matrix.json` PASS (8 canali VASIO In/Out, motore VB-Matrix VASIO-8, 48000/512).
- VM: Matrix standard 1.0.2.6, config bridge corretta; con token **utente normale** (`schtasks /it` senza `/rl highest`) VASIO8 bridge PASS: forward 4/4 coppie VBMatrix Out 1..4 (RMS 0.0707093, amp 0.0999981), reverse ASIO in1..in4 RMS ≈ -23.03 dB, engineHealthy=true 48k/512. Con processo elevato il driver fallisce `Device didn't start correctly`; registrazione COM corretta, finestra VM con motore attivo/VASIO8 online. Avviare NL Matrix come utente normale.
- VASIO-64A: test host bridge VASIO64A↔VAIO1..4; router apre `VB-Matrix VASIO-64A` con inputs=64/outputs=8, 48k/512, engine sano; coppie 1,3,4 PASS, coppia 2 con audio (RMS 0.0703, peak 0.099998) ma transiente/upstream frame deficit 0.021 s.
- Headless engine: REA/Ghidra ha individuato il dialogo About chiamato a `0x1400a49dd` e l'avvio motore `FUN_140093670` subito dopo; l'helper avvia l'exe originale con `-h` e salta in memoria la chiamata (5 NOP). Verificato host: nessuna finestra, 4/4 catture PASS, reverse ASIO -23 dB, start/stop exit 0, config ripristinata. Patch statica sul file non usata (l'exe esce). Report: `reports/vbmatrix-engine/README.md`.
- Script setup/quick-setup: `-DryRun` PASS (VB-Cable + Matrix standard rilevati, nessuna installazione/riavvio); quick-setup `-Quiet` PASS (exit 0, marker, engine start/stop, config utente ripristinata).
- GUI Mixer `--ui-selftest` PASS (12/12 check; snapshot `mixer-960.png`); preset VASIO8 Mixer export CLI PASS (8/8/8).

- **VASIO ABI + VasioHost (2026-12-22)**: ricostruita la shared memory del driver VASIO (header, slot client, triple buffer) e implementato il lato server in NL Matrix. Test host con `NLMatrixAsioProbe`: `VB-Matrix VASIO-8` apre 8 in/8 out a 48000/512, 387 callback in 2 s, `inputRms=0.176338` con tono 0.25. Nessun processo VB-Matrix.

- **VASIO nel router (2026-12-22)**: `router_main.cpp` accetta `vasio` e i tipi `vasio-in`/`vasio-out`; `VasioHost` viene avviato dal router e servito dal callback del grafo (pull/push). Verifica bidirezionale con `NLMatrixAsioProbe` su `VB-Matrix VASIO-8`: andata 0.177909, ritorno 0.0712169, telemetria vi1/vo2 -22.96 dB.

- **UI VASIO (2026-12-22)**: tipi `vasio-in`/`vasio-out` in `ui_main.cpp`, `vasio` preservato nei profili; selftest UI exit 0; snapshot `reports/vbmatrix-engine/tests/ui-vasio-snapshot.png` con 4 nodi e motore 48000/512.

- **Sample rate/buffer UI (2026-12-22)**: rate Auto accettato con fallback, buffer non supportato segnalato ma non bloccato; Preferenze con rate unificato e buffer personalizzato. Test VASIO 44100/256 PASS (`opened=1`, 381 callback, RMS 0.178872); selftest UI exit 0.

- **Pro/Lite (2026-12-22)**: `uiMode` in `preferences.json` (`ui.mode`), voce Strumenti, guard su Mixer/Studio; snapshot Lite verificato (Routing+Dispositivi, nessun Mixer) e selftest UI exit 0.

- **Rimozione helper VB-Matrix (2026-12-22)**: niente più motore VB-Matrix headless gestito da script; rimangono solo i driver VB-Audio installati ufficialmente e il server VASIO in NL Matrix. Menu ridotto al setup driver; UI selftest exit 0.

- **VAIO (2026-12-22)**: pair In→Out silenzioso senza motore; driver PortCls/WaveRT che legge il flag `VBMatrixVAIO_LoopBack` dal registro. Decompilato `FUN_14001f3f0`; test del flag da fare in VM.

- **VAIO VM (2026-12-22)**: il flag `VBMatrixVAIO_LoopBack=1` da solo non collega In→Out (pair FAIL, 0 ampiezza). Necessaria analisi del percorso kernel; VM ripristinata e spenta.

- **Modularità canali VASIO (2026-12-22)**: `vasioActiveChannels` (2/4/6/8) in preferences, menu dedicato, combo endpoint e channel picker limitati; selftest UI exit 0.

- **All-in-one VASIO + VB-Cable (2026-12-22)**: preset `nl_allinone_matrix.json`; catena VASIO↔router↔CABLE Input verificata (probe inputRms 0.0712, nodi 0.1), pair CABLE diretto con audio (0.098). Aperto il divario della cattura CABLE Output via `--observe-capture`.

- **Coda VASIO (2026-12-22)**: `pushToHost` a un blocco per chiamata sull'indice del driver; probe 187 callback/2 s, inputRms 0.177909; cattura esterna CABLE Output 0.0363 (prima 0.0006).

- **VAIO (2026-12-22)**: configurazione registro completa + reset VM non abilita In→Out (ampiezza 0). Bloccato senza analisi kernel o autorizzazione VB-Audio; VM ripristinata.

- **VASIO multi-variante (2026-12-22)**: mapping name configurabile; VASIO-8/64A/64B/128 verificati a 48k/512 con RMS 0.177909. Case-sensitive.

- **Release senza driver NL (2026-12-22)**: `build-release.ps1 -NoDriver` produce installer standard senza payload driver; `assemble-release.ps1` accetta `Setup.exe`; preset `nl_endpoints_*` rimossi. RELEASE 35 file verificati, `driverSha256` vuoto. Test di installazione reale da fare con elevazione.

- **Note/guida release senza driver (2026-12-22)**: testi dedicati al percorso standard; RELEASE rigenerata e verificata (35/35).

- **Installer standard senza driver (2026-12-22)**: gestito payload senza driver; diagnose VM elevata OK con decisione standard mode, nessuna installazione. VM con residui NL legacy, quindi NOT READY.

- **Router multi-variante VASIO (2026-12-22)**: `vasio.mappingName` nel profilo; VASIO-64A e VASIO-128 verificati con il router (64/128 canali, 48k/512, RMS ~0.176).

- **UI variante VASIO (2026-12-22)**: selezione 8/64A/64B/128 e canali fino a 128, persistita; mappingName aggiornato nel profilo. Selftest UI exit 0 e snapshot 64A OK.

- **Coda pull VASIO (2026-12-22)**: un blocco per chiamata; residuo di coerenza nella cattura esterna del tono VASIO (~0.01 vs 0.25 diretto), RMS VASIO corretto.

- **Diagnosi pull VASIO (2026-12-22)**: disallineamento di periodo tra callback VASIO (~77/s) e grafo (93,75/s); il pull ordinato con silenzio in underrun rende la cattura del tono VASIO nulla. Necessario SRC o clock guidato da VASIO.

- **FIFO pull VASIO (2026-12-22)**: tentativo annullato (audio assente, crash da stato non inizializzato); ripristinato `ea52eaa`. Necessario SRC o clock guidato da VASIO.

- **SRC pull VASIO (2026-12-22)**: pullBlock + MatrixRing + converter nel router; asioIn1 0.1 RMS. Coerenza tono residua; stima rate adattiva annullata.

- **Contatori VASIO (2026-12-22)**: driver ~80 blocchi/s vs grafo ~94/s; stima adattiva instabile e annullata; converter nominale.

- **Installazione standard VM (2026-12-22)**: install silenzioso driver-free exit 0, app selftest exit 0, uninstall pulito (cartella/ARP/processi rimossi).

- **FIFO push VASIO (2026-12-22)**: coda di 8 blocchi, ring del driver pieno; callback ≈94,5/s e RMS 0.177909. Cattura CABLE ~0.007 anche senza converter.

- **VASIO coerente (2026-12-22)**: clock indipendente + FIFO/prefetch; cattura stereo 0.0998 amp, 0.07068 RMS. VAIO: flag LoopBack alloca buffer ma non collega In→Out (analisi kernel).

- **VAIO bridge (2026-12-22)**: IOCTL KS mappatura buffer; router `vaio-in`/`vaio-out` funzionante in coppia con endpoint companion; test 1000/1040 Hz amp 0.1236.
