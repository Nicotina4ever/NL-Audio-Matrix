# Test GUI Matrix / Mixer / REAPER — 2026-12-21

Evidenza dei test GUI reali in VM (sessione console, screenshot) sulla build
`0.5.0-alpha 20261221-2030-819b25e` (commit `819b25e`) e su REAPER 7.83.
Il pacchetto pronto per l'uso è in `RELEASE/` (nella root del progetto).

## Testati
- Matrix GUI: avvio, `Carica profilo...`, profilo 8ch, editor sorgente, avvio
  motore con endpoint NL offline, stop motore, `Connessione rapida`, modalità
  `Endpoint Windows (firmati)`.
- Mixer GUI: avvio (motore attivo su ReaRoute ASIO), stop, menu `Profili`,
  `Carica profilo...`, profilo 8ch, wizard `Connessione alla piattaforma`.
- REAPER: ReaScript `NL_Audio_Matrix_ReaRoute.lua` eseguito con REAPER 7.83;
  crea 4 tracce `NL Matrix 1..4` con input ReaRoute 1..4 (`REC 1 512..515`),
  armate e in monitor. Evidenza: `56-reaper-tracks.png`.
- `NLMatrixUI.exe --guiverify`: 8/8 layout PASS (temi, lingue, risoluzioni);
  evidenza in `matrix-guiverify/`.
- `NL Audio Mixer.exe --ui-selftest`: PASS.

## Problemi trovati e corretti
1. **Editor Matrix non sincronizzato dopo il caricamento profilo**: la riga era
   evidenziata ma l'editor mostrava i campi ASIO di default finché non si
   cliccava. Ora l'editor si popola subito.
   *Prima:* `11-matrix-8ch-loaded.png` / `12-matrix-source-click.png` —
   *dopo:* `32-matrix-new-8ch-loaded.png`.
2. **Dialog profili in Documenti invece che in `Presets`**: Matrix apre in
   `C:\NLMatrix\Presets`, Mixer in `C:\NLMatrix\Mixer\Presets`; titoli
   localizzati. *Prima:* `10-matrix-load-dialog.png` / `26-mixer-load-dialog.png`
   — *dopo:* `31-matrix-new-load-dialog.png` / `41-mixer-new-load-dialog.png`.
3. **Stop Matrix bloccato con endpoint offline**: il router non rispondeva e il
   GUI si fermava in `joinRouterReader()`. Ora il router viene terminato dopo
   1.5 s e il reader viene chiuso dopo il kill; lo stop torna a `Fermo`.
   *Prima:* `15-matrix-stop-test.png` / `16-matrix-after-kill-router.png` —
   *dopo:* `33-matrix-new-start-engine.png` / `34-matrix-new-stop.png`.
4. **Falso stato formato in verde** (`richiesto 48000 Hz / 0 — attivo -1 Hz / -1`):
   ora i device non aperti sono ignorati e compare l'avviso ambra
   `Nessun dispositivo audio attivo: ... endpoint offline`.
   *Prima:* `13-matrix-start-engine.png` — *dopo:* `33-matrix-new-start-engine.png`.
5. **Localizzazione**: `Inverti polarità`, `Monitor solo destinazione`,
   `Connessione rapida`, chip `Fermo`/`In esecuzione`/`Avvio`/`Arresto`/
   `Degradato`/`Errore`.
6. **Quick Connect in modalità normale**: partiva su `Endpoint NL (driver)`
   (richiede TESTSIGNING). Ora, senza endpoint NL, parte su
   `Endpoint Windows (firmati)` con i campi render/capture Windows.
   *Prima:* `35-matrix-quickconnect-new.png` — *dopo:*
   `43-matrix-final-quickconnect.png`.

## Screenshot principali
- Matrix: `10`, `11`, `12`, `13`, `15`, `16` (prima) e `30`–`36`, `43` (dopo).
- Mixer: `22`–`27` (prima) e `40`, `41` (dopo).
- REAPER: `56-reaper-tracks.png`.
- Layout: `matrix-guiverify/`.

## Limite noto
Il driver NL auto-firmato non carica in modalità normale (Windows Code 52);
per gli endpoint NL Mic/Return serve la firma Microsoft (attestation/WHQL).
In modalità standard Matrix/Mixer usano gli endpoint già firmati (VB-Audio,
ASIO/WASAPI disponibili) e avvisano chiaramente se un profilo richiede
endpoint NL assenti. L'estensione REAPER (ReaScript ReaRoute) è in
`RELEASE/REAPER/`.
