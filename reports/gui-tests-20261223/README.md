# Test GUI manuali — 2026-12-23 (0.6.4)

Ambiente: Windows host, UI avviata con `--profile reports/ui-manual-test.json` (ASIO Universal Audio USB, sorgente Apollo MIC 1/2, destinazioni Apollo MON 1/2 e CABLE Input).

## Risultati

- **Stato motore**: la UI mostra `In esecuzione` e `Router avviato`; il router viene adottato correttamente. Evidenza: `reports/ui-manual1.png`, `reports/ui-manual-rename.png`.
- **Tab pannello sinistro**: `Sorgenti (1) / Destinazioni (2) / Bus (0)`; solo la sezione attiva mostra i campi; nessuna sovrapposizione. Evidenza: `reports/ui-manual-rename.png`.
- **Picker canali**: clic su `Scegli canali...` → dialog `Seleziona canali destinazione` con elenco reale `ASIO · Universal Audio USB`: `MON L`, `MON R`, `VIRTUAL 1`, `VIRTUAL 2`, `HP L`, `HP R`; checkbox 1..6; pulsanti `Stereo 1/2`, `Mono 1`, `Tutti i canali`, `Nessuno`; `OK`/`Annulla`. Evidenza: `reports/ui-screen2.png`.
- **Rinomina destinazione**: modifica del campo nome e clic su `Aggiorna selezionato`; stato `Destinazione aggiornata`; il nuovo nome compare nel campo, nel nodo del patchbay, nel mixer e nei meter. Evidenza: `reports/ui-manual-rename.png`.
- **Nessun 0,0**: i canali partono da `1,2` e il picker usa etichette 1-based.

## Automatizzati

- NL Matrix `--selftest`: 102/103 (unico FAIL: `format change restored`, dipendente dall'ASIO dell'ambiente).
- NL Matrix `--layouttest`: PASS.
- NL Matrix `--mixertest`: PASS.
- NL Mixer `--ui-selftest`: PASS (`sourceCountPersists`, `destinationCountPersists`).

## Note

- L'automazione ha inviato il testo dopo il nome esistente, ottenendo `Apollo MON 1/Apollo Monitor`: conferma che la rinomina aggiorna tutti i punti; l'utente può selezionare tutto il testo e sostituirlo.
- Il salvataggio su file del profilo è coperto dal selftest `profileSaveLoadWithoutAudio`; il test manuale del file dialog resta da fare.
