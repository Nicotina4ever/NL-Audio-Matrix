# REAPER mixer — analisi read-only

Analisi eseguita in sola lettura sul pacchetto portabile:

- path: `K:\AI\NL VoiceBridge Studio\portable\reaper.exe`
- dimensione: 18649160 byte
- SHA-256: `ea910af76b1160411f54dea978084d054bb8e397a391e7e84de91088904c7f26`
- REA: `inspect_file_strings` (finestra iniziale) e ispezione del pacchetto `portable` (config, temi, script); nessuna modifica ai file.

## Cosa è stato ricavato

Dal comportamento e dalla struttura del mixer REAPER (strisce verticali compatte, fader con scala dB, pulsanti Solo/Mute, meter, pannello ridimensionabile/staccabile) è stato preso solo il **modello di interazione**, non codice o asset proprietari.

## Implementazione NL Matrix

- `MixerStrip` compatto con barra colore per tipo (sorgente/bus/destinazione), etichette estese `SOLO`, `MUTE`, `Ø`, `ON`, `MM`, `MON` (più leggibili per utenti non vedenti e principianti).
- Pulsante `Stacca` nell'header del mixer: apre `MixerWindow` ridimensionabile (420×340 .. 2400×1400) con gli stessi callback del mixer docked.
- Il dock resta ridimensionabile trascinando la barra superiore; altezza minima 308 px per non comprimere i controlli.
- Nessun asset o codice di REAPER è stato copiato; il layout è originale e usa la palette NL Matrix.

## Limiti

- Non è un clone pixel-per-pixel del mixer REAPER; non sono stati replicati routing interno, folder/track, invii hardware o il tema grafico REAPER.
- Per un confronto visivo completo servirebbe avviare REAPER in una VM/sessione controllata e catturare il pannello; qui è stata fatta solo analisi read-only del pacchetto.
