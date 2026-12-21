# REAPER - NL Audio Matrix / NL Audio Mixer

ReaRoute e' l'estensione ASIO di REAPER: e' inclusa nell'installer di REAPER
(componente opzionale). Non serve un driver separato: verifica in REAPER
`Options > Preferences > Audio > Device > ASIO > ReaRoute ASIO`.
Se non compare, reinstalla REAPER selezionando ReaRoute.

## Installazione
1. Esegui `INSTALL-REAPER-EXTENSION.bat`: copia il ReaScript in
   `%APPDATA%\REAPER\Scripts\NL Audio Matrix\` e i preset ReaRoute nelle
   cartelle Presets di NL Matrix/Mixer (installati e portable della release).
2. In REAPER: `Actions > Show action list > New action > Load ReaScript...`,
   seleziona `%APPDATA%\REAPER\Scripts\NL Audio Matrix\NL_Audio_Matrix_ReaRoute.lua`.
3. Esegui l'azione: crea 4 tracce `NL Matrix 1..4` con input ReaRoute 1..4,
   armate e in monitor. Il preset predefinito e' 4 canali mono; puoi cambiare
   `NUM_TRACKS` e `STEREO` in cima allo script.

## Uso con NL Matrix / Mixer
- In NL Matrix: `Carica profilo...` -> `rearoute_4ch_matrix.json` (in `Presets`).
- In NL Mixer: `Profili > Carica profilo...` -> `rearoute_4ch_mixer.json`.
- Avvia il motore e riproduci le sorgenti; REAPER riceve i canali ReaRoute 1..4.
- Se usi Apollo/Focusrite direttamente in REAPER, non serve ReaRoute: instrada
  NL Matrix verso le uscite della scheda e registra gli ingressi hardware come
  sempre. Il percorso ReaRoute e' opzionale.

## Verifica eseguita
- Testato con REAPER 7.83: lo script crea 4 tracce `NL Matrix 1..4` con input
  ReaRoute 1..4 (`REC 1 512..515`), armate e in monitor. Evidenza:
  `56-reaper-tracks.png` (in questa cartella).

## File
- `NL_Audio_Matrix_ReaRoute.lua` - ReaScript (estensione REAPER).
- `INSTALL-REAPER-EXTENSION.bat` + `install-reaper-extension.ps1` - installazione.
- `Presets/rearoute_4ch_matrix.json`, `Presets/rearoute_4ch_mixer.json` - preset.
