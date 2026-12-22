# VB-Audio Matrix / VB-Cable — analisi REA e integrazione VASIO-8

Data: 2026-12-21/22. Stato: analisi statica REA/Ghidra completata; integrazione del motore Matrix standard 1.0.2.6 con **VASIO-8** (8 canali ASIO) verificata su host. Il percorso Coconut/8 VAIO è stato ritirato su richiesta dell'utente; non serve installare Coconut.

## 1. Conclusione

- **Non esiste un eseguibile/DLL engine-only**: il motore di routing è dentro `VBAudioMatrix_x64.exe` / `VBAudioMatrix.exe`.
- La Matrix standard 1.0.2.6 ha 4 slot VAIO e 4 slot VASIO (VASIO8, VASIO64A, VASIO64B, VASIO128). **VASIO-8 è un driver ASIO virtuale a 8 canali** (8 input + 8 output), registrato come `VB-Matrix VASIO-8`; la Matrix standard lo espone senza Coconut.
- NL Matrix apre `VB-Matrix VASIO-8` come dispositivo ASIO: verificato 8 input/8 output a 48 kHz/512, engine sano, toni presenti su tutti i canali (`in1..in4` RMS ≈ -23 dB). 8 canali = 4 coppie stereo; per più canali la Matrix standard offre VASIO-64A/B e VASIO-128.
- **Bridge VASIO-8 ↔ VAIO1..4 verificato in entrambe le direzioni**: NL Matrix apre VASIO-8 (8 canali ASIO); le 4 VAIO (VBMatrix In/Out 1..4) sono gli endpoint Windows; il motore Matrix standard fa da ponte. 8 canali totali (4 coppie stereo), senza Coconut.

## 2. Reverse engineering (REA/Ghidra)

- `VBAudioMatrix_x64.exe` SHA-256 `07cfc0432840e86315aea01d57adc77207047a46c8b3ba17c8a45eb30b5ccd84`, PE x86_64, 1510 procedure; entry `0x1400ab670` → `__tmainCRTStartup` → WinMain `0x1400aa500`; parser riga di comando `FUN_140068d20`; creazione finestra `FUN_1400aa1c0`.
- Flag: `-l"file.xml"`/`-L` (config), `-h` (hide), `-m` (minimizzata), `-t` (tray), `-R` (seconda istanza: restart motore).
- `VBAudioMatrix.exe` 32-bit (SHA-256 `45f7a5c98f9059341f1d931fae481d98e1162684ca3df08ad231847b845e3fe6`) stessa app/motore.
- Altri binari: `VBMatrixVAIO_ControlPanel.exe` e `VBCABLE_ControlPanel.exe` = pannelli; `VBMatrixVAIO_Setup_x64.exe` / `VBCABLE_Setup_x64.exe` = installer; `vbregsvr64.exe` = registrazione COM/ASIO; `VBANScreen.exe` = VBAN Screen; DLL VASIO = driver ASIO virtuali; `.sys` VAIO firmato Microsoft WHAC. Tutte le firme Authenticode VB-Audio controllate sono valide.
- Bundle REA: `reports/vbmatrix-re/rea-evidence.json` (260 record).

## 3. Finestra About/Registration e avvio motore

- All'avvio l'app standard mostra `About / Registration info...` (dialog #32770) con `Buy Online`, `Activate` e il pulsante **`Still Evaluating`** (countdown). WM_CLOSE/Escape/IDCANCEL non la chiudono e il motore non parte.
- La chiusura corretta è un clic su `Still Evaluating` (client ≈ 83% larghezza, 91% altezza). `vbmatrix-engine.ps1` ora clicca automaticamente il pulsante, attende la chiusura della finestra e nasconde la main window. Cattura: `reports/vbmatrix-host-vasio/run1/about-vasio.png`.
- Test helper: `start` exit 0, `stop` exit 0, configurazione utente/registro ripristinati.

## 4. Test VASIO-8

- Config Matrix: `reports/vbmatrix-host-vasio/vbmatrix-vasio8-loopback.xml` (VASIO8 online, VAIO offline, 8 punti VASIO8 in 1..8 → out 1..8, nessun AMDevice, clock interno, VBAN off).
- Router NL Matrix: `reports/vbmatrix-host-vasio/router-vasio8.json` (ASIO `VB-Matrix VASIO-8`, 4 toni test → VASIO out 1..8, VASIO in 1..8 → null).
- Telemetria (`reports/vbmatrix-host-vasio/run2/router.telemetry.log`): `asio=VB-Matrix VASIO-8`, `engineHealthy=true`, `engineRate=48000`, `engineBuffer=512`, device `inputs=8`, `outputs=8`, `in1..in4 rmsL/rmsR ≈ -23.0 dB`, `online=true`.
- Bridge forward (`run-bridge-forward`): 4 toni da NL Matrix ASIO out → VASIO8 → VAIO1..4 → `VBMatrix Out 1..4`: tutte e 4 le catture **PASS** (RMS 0.0707093, ampiezza 0.0999981, picco 0.0999985).
- GUI Matrix (`--profile vbmatrix_vasio8_matrix.json --snapshot`): profilo caricato, motore `VB-Matrix VASIO-8`, 8 sorgenti VASIO In e 8 destinazioni VASIO Out, 8 connessioni 1:1, 48000 Hz/512 (snapshot `reports/vbmatrix-host-vasio/gui/matrix-vasio8-snapshot.png`).
- **Avvio headless (no GUI/About)**: analisi REA/Ghidra del 2026-12-22; il dialogo About all'avvio è chiamato a `0x1400a49dd` (RVA `0xA49DD`) e il motore parte subito dopo. L'helper avvia l'exe originale con `-h` e salta in memoria la chiamata (5 NOP); nessuna finestra visibile, processo in background. Verificato host: 4/4 catture PASS, reverse ASIO `in1..in4` RMS ≈ -23 dB, `MainWindowHandle=0`; helper start/stop exit 0. Dettagli: `reports/vbmatrix-engine/README.md`.
- GUI Mixer (`--ui-selftest`): **PASS** (exit 0; 12/12 check, snapshot `reports/vbmatrix-host-vasio/mixer-selftest/mixer-960.png`); preset `vbmatrix_vasio8_mixer.json` export CLI PASS (8 sorgenti/8 dest/8 rotte).
- Script installer/first-run: `vbmatrix-setup.ps1 -DryRun` **PASS** (VB-Cable e Matrix standard rilevati, nessuna installazione/riavvio); `vbmatrix-quick-setup.ps1 -Quiet` **PASS** (exit 0, `quick-setup.done` creato, engine start exit 0, stop e configurazione utente ripristinata).
- Bridge reverse (`run4`): 4 toni da NL Matrix render `VBMatrix In 1..4` → VAIO1..4 → VASIO8 → ASIO in 1..8: `in1..in4` RMS ≈ -23.02 dB, online=true; helper start/stop exit 0.
- Helper `vbmatrix-engine.ps1` start/stop: exit 0; il motore viene avviato con bridge VASIO8↔VAIO1..4 e la finestra About viene chiusa con clic automatico.

## 5. Integrazione NL Matrix

- `tools/vbmatrix/vbmatrix-engine.ps1`: genera la config VASIO8 (loopback 1..8), clicca `Still Evaluating`, nasconde la finestra, salva/ripristina configurazione utente e registro. Template: `tools/vbmatrix/vbmatrix-engine-template.xml` (VASIO8 online).
- `tools/vbmatrix/vbmatrix-setup.ps1`: usa il setup ufficiale **Matrix standard 1.0.3.0** (`VBAudioMatrix_Setup_v1030.zip`), non Coconut; `vbmatrix-quick-setup.ps1` avvia il motore al primo accesso.
- Preset: `app/profiles/vbmatrix_vasio8_matrix.json` (8 ASIO in → 8 ASIO out, 8 rotte 1:1, driver `VB-Matrix VASIO-8`) e `vbmatrix_vasio8_mixer.json` (8 sorgenti/8 destinazioni ASIO, 8 rotte 1:1; export Mixer validato). I preset `vbmatrix_4x4_*`/`vbmatrix_8x8_*` VAIO/Coconut sono stati rimossi.
- Menu NL Matrix → Strumenti: `Installa / configura VB-Matrix e VB-Cable...`, `Avvia`, `Arresta`, `Riavvia`, `Stato motore VB-Matrix` (ID 8001–8005).
- Installer: 16 endpoint NL (8 coppie) resta il percorso driver NL; per VB-Matrix non serve il driver NL. `ExpectedEndpointNames` aggiornato a 16; test suite endpoints8 8+8.

## 6. Cosa manca / prossimi passi

1. Rebuild `RELEASE/` con helper bridge VASIO8↔VAIO1..4, template, preset `vbmatrix_vasio8_*` e LEGGIMI aggiornato (in corso).
2. Test GUI Matrix con preset `vbmatrix_vasio8_matrix.json`: **PASS** (snapshot 8 canali); GUI Mixer `--ui-selftest`: **PASS** (12/12); test visivo del solo preset VASIO8 nel Mixer ancora da fare.
3. **VASIO-64A** testato su host: il router apre `VB-Matrix VASIO-64A` con `inputs=64`, `outputs=8` (richiesti), 48 kHz/512, engine sano; bridge VASIO64A↔VAIO1..4: coppie 1,3,4 PASS (RMS 0.0707, amp 0.099998), coppia 2 con audio presente (RMS 0.0703, peak 0.099998) ma `pass=False` per transiente/upstream frame deficit 0.021 s. Il driver 64 canali è utilizzabile; per 16+ canali serve mappare più endpoint (VASIO-64B/128 o altri).
4. Eventuale supporto a più di 8 canali: testare VASIO-64A/B o VASIO-128 (stessi driver standard).
5. **VM**: test VASIO8 bridge **PASS** con token utente normale (`schtasks /it` senza `/rl highest`): forward 4/4 coppie VBMatrix Out 1..4 PASS (RMS 0.0707093, amp 0.0999981), reverse ASIO in1..in4 RMS ≈ -23.03 dB, engineHealthy=true, 48000/512. Con processo **elevato** (Amministratore) il driver ASIO risponde `Device didn't start correctly`; la registrazione COM è corretta e la finestra VM mostra motore attivo/VASIO8 online. Quindi VASIO-8 richiede che Matrix e NL Matrix girino con lo stesso token utente **normale** (non Amministratore); il quick setup da RunOnce gira come utente normale. Evidenza: `reports/vbmatrix-vm/vm-test-output-medium.log`, `vm-main.png`.
6. Documenti TASKS/DEVELOPMENT_STATE/TEST_STATUS aggiornati con esito VASIO8, GUI snapshot e blocco VM.

## 7. Evidenza

- `reports/vbmatrix-re/rea-evidence.json` — bundle REA.
- `reports/vbmatrix-host-vasio/run1/about-vasio.png` — finestra About/Registration con `Still Evaluating`.
- `reports/vbmatrix-host-vasio/run1/router-vasio8.telemetry.log`, `run2/router.telemetry.log`, `run-bridge-forward/` (forward 4 coppie PASS), `run4/` (reverse ASIO in1..in4) — device VASIO-8 8 in/8 out e bridge VAIO.
- `reports/vbmatrix-host-vasio/gui/matrix-vasio8-snapshot.png` — GUI Matrix con preset VASIO-8.
- `reports/vbmatrix-host-vasio/preset-validation/vbmatrix_vasio8_mixer.engine.json` — export Mixer (8 sorgenti/8 dest/8 rotte).
- `reports/vbmatrix-re/downloads/` — pacchetti ufficiali VB-Cable/Matrix (non distribuiti).
