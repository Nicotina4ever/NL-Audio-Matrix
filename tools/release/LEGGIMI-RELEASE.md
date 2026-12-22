# NL Audio Matrix / NL Audio Mixer — Release {{BUILD_ID}}

**Build {{BUILD_ID}}** · commit `{{COMMIT}}` · {{VERSION}} · {{BUILT_UTC}}

## Inizia qui

| Cosa vuoi fare | File da aprire |
|---|---|
| **Installare NL Audio Matrix** (modalità standard, senza test signing) | [INSTALL-NL-AUDIO-MATRIX.exe](INSTALL-NL-AUDIO-MATRIX.exe) |
| **Avviare Matrix senza installare** | [AVVIA-MATRIX.bat](AVVIA-MATRIX.bat) oppure [Matrix/NLMatrixUI.exe](Matrix/NLMatrixUI.exe) |
| **Avviare NL Audio Mixer senza installare** | [AVVIA-MIXER.bat](AVVIA-MIXER.bat) oppure [Mixer/NL Audio Mixer.exe](Mixer/NL%20Audio%20Mixer.exe) |
| **Installare l'estensione REAPER (ReaRoute)** | [REAPER/INSTALL-REAPER-EXTENSION.bat](REAPER/INSTALL-REAPER-EXTENSION.bat) |
| **Istruzioni REAPER** | [REAPER/README-REAPER.md](REAPER/README-REAPER.md) |
| **Preset Matrix / Mixer** | `Matrix/Presets/`, `Mixer/Presets/` |
| **Preset ReaRoute per REAPER** | `REAPER/Presets/` |
| **Motore VB-Matrix / VB-Cable (opzionale)** | NL Matrix → Strumenti → VB-Matrix |
| **ZIP di backup / portabilità** | `Portable/` |
| **Guide e note** | `Documentazione/` |

## Installazione consigliata
1. Doppio clic su `INSTALL-NL-AUDIO-MATRIX.exe`.
2. Scegli la **modalità standard** (senza test signing / senza driver NL): Matrix viene installato in `C:\NLMatrix`, con Router, preset, scorciatoie e disinstallatore. Il driver NL auto-firmato non viene installato e non serve per l'uso normale.
3. Avvia **NL Audio Matrix** dal menu Start o dal desktop.

In alternativa usa direttamente le versioni portable: `AVVIA-MATRIX.bat` e `AVVIA-MIXER.bat` (nessuna installazione, nessun driver).

## REAPER (ReaRoute)
1. ReaRoute ASIO è il componente ASIO di REAPER (installato con REAPER; verifica in `Options > Preferences > Audio > Device > ASIO > ReaRoute ASIO`).
2. Esegui `REAPER/INSTALL-REAPER-EXTENSION.bat`: copia il ReaScript `NL_Audio_Matrix_ReaRoute.lua` in `%APPDATA%\REAPER\Scripts\NL Audio Matrix\` e i preset ReaRoute nelle cartelle Presets.
3. In REAPER: `Actions > Show action list > New action > Load ReaScript...` e seleziona il file installato; esegui l'azione. Crea 4 tracce `NL Matrix 1..4` con input `ReaRoute 1..4`, armate e in monitor (testato con REAPER 7.83).
4. In Matrix carica `rearoute_4ch_matrix.json`; in Mixer carica `rearoute_4ch_mixer.json`; avvia il motore.
5. Se usi Apollo/Focusrite direttamente in REAPER, ReaRoute non serve: instrada Matrix verso la scheda e registra gli ingressi hardware come sempre.

## Driver VB-Audio (VASIO/VAIO e VB-Cable, opzionale)
1. Installa i driver ufficiali VB-Audio: **VB-Matrix** per VASIO/VAIO, **VB-Cable** per il Mixer. Da NL Matrix: **Strumenti → Installa driver VB-Audio (VB-Matrix e VB-Cable)...**, oppure i setup dal sito vb-audio.com.
2. NL Matrix usa direttamente i driver VASIO/VAIO: **non serve avviare VB-Matrix, la sua GUI o un motore esterno**. Il server VASIO è dentro NL Matrix.
3. I preset `vbmatrix_vasio8_*` instradano 8 canali VASIO; le 4 coppie VAIO restano endpoint Windows normali. **Avvia NL Matrix come utente normale (non Amministratore)**: con processo elevato il driver ASIO VASIO non si apre.
4. VB-Audio è donationware: i setup ufficiali vengono eseguiti separatamente e non sono ridistribuiti in questo pacchetto.

## Cosa c'è dentro
- `Matrix/` — NL Audio Matrix portable (UI + Router + Presets).
- `Mixer/` — NL Audio Mixer portable (UI + Router + EndpointCheck + Presets).
- `REAPER/` — ReaScript, installer, README e preset ReaRoute.
- `Portable/` — ZIP completi (Matrix+Mixer, solo Matrix, solo Mixer).
- `Documentazione/` — guida installazione, note sicurezza, release notes, guida sessioni remote.
- `BUILD_INFO.json`, `SHA256SUMS.txt` — build e impronte dei file.

## Note importanti
- **Driver NL**: il driver NL auto-firmato non carica in modalità normale (Windows Code 52); per gli endpoint NL Mic/Return serve la firma Microsoft (attestation/WHQL). In modalità standard usa gli endpoint già firmati (VB-Audio, ASIO/WASAPI disponibili). Matrix/Mixer funzionano con questi e mostrano un avviso chiaro se un profilo richiede endpoint NL assenti.
- **Testato**: GUI Matrix/Mixer in VM, `--guiverify` 8/8 layout PASS, Mixer `--ui-selftest` PASS, ReaScript REAPER 7.83 verificato (4 tracce `NL Matrix 1..4`, input ReaRoute 512..515).
- **Sicurezza e rischi**: vedi `Documentazione/LEGGIMI-SICUREZZA.txt` e `docs/11_RISKS_LICENSES.md` nel progetto.
