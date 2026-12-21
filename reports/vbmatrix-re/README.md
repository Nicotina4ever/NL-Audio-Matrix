# VB-Audio Matrix / VB-Cable — analisi REA e integrazione motore

Data: 2026-12-21. Stato: analisi statica completata con REA/Ghidra 12.2; test runtime del motore nascosto eseguito sul PC host; integrazione NL Matrix e script installer aggiunti. Il test Coconut 8 coppie resta da fare dopo l'installazione del pacchetto Coconut.

## 1. Conclusione: dove è il motore

- **Non esiste un eseguibile o una DLL 'engine-only' separata.** Il motore di routing è incorporato in `VBAudioMatrix_x64.exe` (e nella variante 32-bit `VBAudioMatrix.exe`).
- `VBAudioMatrix_x64.exe` (SHA-256 `07cfc0432840e86315aea01d57adc77207047a46c8b3ba17c8a45eb30b5ccd84`, PE x86_64, 1510 procedure, 1674 stringhe) ha entry point `0x1400ab670` (`entry` → `__tmainCRTStartup` → `FUN_1400aa500`, WinMain).
- WinMain crea il mutex `VBAudioMatrix-{B2887766-0F81-443f-BA13-1E20612CBB91}`, inizializza l'applicazione, chiama il parser della riga di comando `FUN_140068d20`, avvia il motore (`FUN_140054cc0`, `FUN_140024f60`), crea la finestra (`FUN_1400aa1c0`) e entra nel message loop `GetMessageA`/`DispatchMessageA`.
- Il motore è quindi accoppiato a stato globale, message loop, configurazione XML e driver VAIO. Non c'è un export/entry point pubblico del motore. Estrarre il codice in un binario autonomo richiederebbe di re-hostare funzioni, globals, thread e driver: è un progetto di reverse engineering/derivazione, non una semplice estrazione. La via supportata e verificata è avviare l'app ufficiale **con la finestra nascosta** e controllarla da NL Matrix.

### Flag di riga di comando trovati nel binario

| Flag | Effetto | Evidenza |
|---|---|---|
| `-l"file.xml"` / `-L"file.xml"` | carica una configurazione specifica; Matrix deve essere chiuso | parser `FUN_140068d20`; stringa `Load Config by Command Line : ` a `0x1400c1e88`; `FUN_140097b20` |
| `-h` / `-H` | imposta `HideMode`/`DAT_14011e038`; la creazione finestra chiama `ShowWindow(hWnd, 0)` | parser `FUN_140068d20`; `FUN_1400aa1c0`; registro `HideMode` |
| `-m` / `-M` | avvio minimizzato (`ShowWindow(hWnd, 2)`) | `FUN_1400aa1c0` |
| `-t` / `-T` | imposta `_DAT_14011d2e8` (flag tray/usato dal menu System Tray) | parser `FUN_140068d20` |
| `-R` / `-r` (seconda istanza) | segnala all'istanza esistente di riavviare il motore audio; `FUN_140068e40` imposta `DAT_14011e03c` e WinMain invia `WM_COMMAND 0x111, 0x50` | `FUN_140068e40`; manuale VB-Matrix |

Nota: il manuale ufficiale documenta `-l` e `-R`; `-h`, `-m`, `-t` sono presenti nel binario ma non documentati. L'app standard 1.0.2.6 mostra comunque la finestra `About / Registration info...` all'avvio (finestra modale di registrazione/valutazione); va chiusa (WM_CLOSE) o eliminata dall'avvio perché il motore parta. Il pacchetto Coconut 2.0.3.0 include anche l'app standard.

### Verifica runtime del motore nascosto

- Config di test: `reports/vbmatrix-hidden-engine-test/run1/vbmatrix-loopback.xml` (60.802 byte, derivata dalla configurazione utente: VAIO1 online, nessun AMDevice, clock interno master, punti VAIO1 ch1/ch2 → VAIO1 ch1/ch2, MidiMap mantenuto, VBAN off).
- App avviata con `-h -l"..."`; chiusa la finestra About/Registration, nascosta la finestra principale; test con `NLMatrixRouter` (tono 1 kHz / 1040 Hz, livello 0.10) e `NLMatrixEndpointCheck --observe-capture` su `VBMatrix Out 1 (VB-Audio Matrix VAIO)`.
- **Risultato PASS** (`run1/capture2.json`): canale 1 RMS `0.0706116342`, ampiezza `0.0992430616`; canale 2 RMS `0.070604757`, ampiezza `0.0991815216`. Il driver VAIO da solo, con app chiusa, dà RMS 0 (`reports/vbmatrix-loopback-test/run1/summary.json`): il routing lo fa il motore nell'app.
- Configurazione utente e registro ripristinati dopo i test (`run1/backup-settings`, `run1/registry-backup.reg`; hash verificato).
- Test successivi con lo script `vbmatrix-engine.ps1` (start/stop) hanno confermato l'avvio nascosto e il routing (tono 1 kHz/1040 Hz presente, picco 0.100), ma `NLMatrixEndpointCheck` ha riportato `pass=False` per `startupTransient`/ampiezza stimata ~0.05 in alcune catture. Il primo test controllato è PASS; il transiente dello script va ancora stabilizzato (vedi §5).

## 2. Altri binari: ruoli

| Binario | SHA-256 | Ruolo |
|---|---|---|
| `VBAudioMatrix.exe` (32-bit) | `45f7a5c98f9059341f1d931fae481d98e1162684ca3df08ad231847b845e3fe6` | stessa app/motore, variante 32-bit; stesse stringhe `HideMode`, `Show Matrix`, `Restart Audio Engine`, `Command Line` |
| `VBMatrixVAIO_ControlPanel.exe` | `279224e4e98ab70062455964023ea3bf28ba951781ee9dcc149d18ee2395c6cd` | pannello controllo driver VAIO (buffer, latenza, volume, loopback); non è il motore di routing |
| `VBMatrixVAIO_Setup_x64.exe` | (identico in `C:\Program Files\VB\VBMatrixVAIO`) | installer del driver VAIO (stile VBCABLE_Setup); non è il motore |
| `vbregsvr64.exe` | `f2b62bef11048c74a7d1b2cd8e217738b3a7d627de6d001b298f034116626e6b` | helper registrazione COM (`DllRegisterServer`) per i driver VASIO; non è il motore |
| `VBANScreen.exe` | `332ad731f1150d5bd03d6ce8a16c9668f53d424068c5dfc83333ee48dcf2f659` | VBAN Screen (video/schermo in rete); non è il motore di routing |
| `C:\Program Files\VB\CABLE\VBCABLE_Setup_x64.exe` | — | installer ufficiale VB-Cable |
| `C:\Program Files\VB\CABLE\VBCABLE_ControlPanel.exe` | — | pannello controllo VB-Cable |
| `C:\Program Files\VB\VBMatrixVAIO\VBMatrixVAIO_Setup_x64.exe` | — | installer VAIO, identico a quello nella cartella Matrix (hash verificato) |
| `vbmatrixvaio64_win10.sys` | — | driver kernel VAIO, firmato **Microsoft Windows Hardware Compatibility Publisher** (WHQL), valido |
| `vbmatrix_vasio*_driver64.dll` | — | driver ASIO virtuali (shim), firmati VB-Audio; non contengono il motore di routing |

Tutte le firme Authenticode dei binari VB-Audio controllati sono **Valid** (BUREL VINCENT / Vincent Burel). `VBMatrixVAIO_Setup_x64.exe` e `vbmatrixvaio64_win10.inf` sono byte-identici nelle due cartelle.

## 3. VB-Cable e VB-Matrix Coconut: pacchetti ufficiali

- VB-Cable: `https://download.vb-audio.com/Download_CABLE/VBCABLE_Driver_Pack46.zip` (1.324.680 byte, SHA-256 `BC44E8974191A5A2427D6C979E2DAB08DBB09925F3F435DFA2F0BA3E45B6EB90`), contiene `VBCABLE_Setup_x64.exe` 937.728 byte.
- VB-Matrix Coconut: `https://download.vb-audio.com/Download_Mixer/VBAudioMatrix_Setup_v2030.zip` (33.644.278 byte, SHA-256 `C011704A55AAB1342CE0C2D191AB25AF45F1003B46D0D077ABFFDEAD8562C3B3`), contiene `VBAudioMatrixCoconut_Setup.exe` 34.106.400 byte. Il pacchetto Coconut installa anche l'app standard e abilita 8 VAIO (fino a 8 canali ciascuno).
- Il setup Matrix standard 1.0.3.0 è `https://download.vb-audio.com/Download_Mixer/VBAudioMatrix_Setup_v1030.zip`; per l'obiettivo 8 coppie usare Coconut.
- I setup ufficiali sono firmati VB-Audio (verificato). Lo script `vbmatrix-setup.ps1` li scarica dal sito ufficiale, verifica la firma, li esegue separatamente con `-i -h`/`-h -i` e richiede il riavvio; non li ridistribuisce e non li incorpora nel pacchetto NL.

## 4. EULA VB-Audio (nota fattuale)

`C:\Program Files (x86)\VB\VBAudioMatrix\readme.txt`: il setup può essere copiato/diffuso così com'è con accredito a `www.vb-audio.com` e nota donationware; è vietato integrare tutto o parte del pacchetto in un'altra procedura di installazione. Per questo l'integrazione NL usa: (a) download del setup ufficiale dal sito VB-Audio, (b) esecuzione separata del setup ufficiale, (c) nessuna DLL/binario VB-Audio ridistribuito dentro l'installer NL. Se si vuole un'installazione completamente integrata/silenziosa, serve un accordo con VB-Audio.

## 5. Integrazione NL Matrix (cosa è stato fatto)

- `tools/vbmatrix/vbmatrix-engine.ps1`: start/stop/restart/status del motore; genera `%LOCALAPPDATA%\NL Audio Matrix\VBMatrix\engine.xml` dalla configurazione VB-Matrix installata, preferisce `VBAudioMatrixCoconut_x64.exe` (8 VAIO) e usa `VBAudioMatrix_x64.exe` come fallback; per Coconut abilita 8 slot VAIO; chiude la finestra About/Registration, nasconde la finestra principale, salva/ripristina configurazione utente e registro; log in `engine.log`.
- `tools/vbmatrix/vbmatrix-setup.ps1`: rileva VB-Cable/VB-Matrix, scarica i pacchetti ufficiali, verifica le firme, esegue i setup, imposta RunOnce `NLMatrixVBQuickSetup` e propone il riavvio.
- `tools/vbmatrix/vbmatrix-quick-setup.ps1`: al primo accesso dopo il riavvio rimuove RunOnce, avvia una volta il motore nascosto con `vbmatrix-engine.ps1 start`, scrive `quick-setup.done` e mostra conferma.
- NL Matrix (`app/src/ui_main.cpp`): menu **Strumenti** → `Installa / configura VB-Matrix e VB-Cable...`, `Avvia motore VB-Matrix`, `Arresta motore VB-Matrix`, `Riavvia motore VB-Matrix`, `Stato motore VB-Matrix` (ID 8001–8005); gli script sono cercati accanto all'eseguibile.
- Packaging: `build-release.ps1` copia i tre script in installer payload e portable; `build-parallel-portable.ps1` li copia in Matrix/Mixer e aggiunge i preset VBMatrix 8x8.
- Preset: `app/profiles/vbmatrix_8x8_matrix.json` (9 sorgenti: 8 ritorni VBMatrix Out 1..8 + mic Focusrite; 8 destinazioni VBMatrix In 1..8; 72 rotte; mixMinus per destinazione = proprio ritorno) e `vbmatrix_8x8_mixer.json` (stessi 9 sorgenti/8 destinazioni; `exclude` = proprio ritorno). Mixer export validato: 9 sorgenti, 8 destinazioni, 64 rotte.
- Preset NL mix-minus corretti: `nl_endpoints_matrix.json` / `nl_endpoints_8ch_matrix.json` ora hanno rotte all-to-all e `mixMinus` per destinazione (d1 esclude s1, …, dN-1 esclude sN-1, dN esclude tutti i remoti); `nl_endpoints_mixer.json` / `nl_endpoints_8ch_mixer.json` hanno `exclude` corretto. Verifica: d1 4ch = s2,s3,s4; d4 = s4; 8ch d8 = s8.
- Installer: `ExpectedEndpointNames` portato a 16 endpoint (NL Mic 1..8, NL Return 1..8); testi UI e LEGGIMI aggiornati; `Run-TestSuite.ps1` endpoints8 aggiornato a 8+8.

## 6. Cosa manca / prossimi passi

1. **Installare Coconut 2.0.3.0** (setup ufficiale, riavvio) su VM o PC di test; verificare 8 VAIO coppie reali, i preset VBMatrix 8x8 e il motore nascosto. Sul PC host è installata la 1.0.2.6 standard (4 VAIO): il test 8 coppie non è stato eseguito.
2. Testare `vbmatrix-setup.ps1` e `vbmatrix-quick-setup.ps1` in VM (download, firma, installazione, RunOnce, riavvio, avvio motore). Sul host è stato eseguito solo `-DryRun` (rileva VB-Cable e Matrix standard, Coconut mancante, setup Coconut scaricato/firmato).
3. Stabilizzare il transiente audio dello script `vbmatrix-engine.ps1` (avvio motore nascosto): il primo test controllato è PASS, ma alcune catture dello script mostrano `startupTransient`/ampiezza stimata ~0.05 con picco 0.100; verificare con Coconut e/o attendere la completa apertura endpoint prima di restituire lo start.
4. Decisione nomi endpoint (non ancora confermata): lasciare `VBMatrix In/Out n` o rinominare in `NL Mic/Return n (VB-Audio Matrix)`; i preset usano i nomi attuali.
5. **Rebuild completato**: build `20261221-2303-b39cdd6` (commit `b39cdd6`; doc release `289d56f`), `RELEASE/` rigenerata (42 file, 34,8 MB, `SHA256SUMS.txt` 42/42 ok), UI selftest exit 0, stringhe menu VB-Matrix presenti in `NLMatrixUI.exe`, script presenti in `RELEASE/Matrix`, `RELEASE/Mixer` e payload installer. L'analisi REA è salvata in `reports/vbmatrix-re/rea-evidence.json` (4.803.856 byte, 260 record).
6. L'integrazione rende VB-Matrix un percorso opzionale/diagnostico (come da AGENTS.md); il core NL resta su endpoint generici. Nessun codice VB-Audio è stato copiato o ridistribuito.

## 7. Evidenza

- Bundle REA: `reports/vbmatrix-re/rea-evidence.json` (tutti i binari aperti, inclusi x64, 32-bit, control panel, setup VAIO, vbregsvr64, VBANScreen, VBCABLE setup/control panel).
- Test loopback: `reports/vbmatrix-hidden-engine-test/run1/` (config, probe, capture PASS, backup configurazione/registro).
- Test script: `reports/vbmatrix-hidden-engine-test/helper-test*` (start/stop; catture con transiente).
- Dry-run setup: log `%LOCALAPPDATA%\NL Audio Matrix\VBMatrix\vb-setup.log`; pacchetti scaricati in `reports/vbmatrix-re/downloads/` (per verifica, non distribuiti).
- Validazione preset Mixer: `reports/vbmatrix-re/preset-validation/*.engine.json`.
