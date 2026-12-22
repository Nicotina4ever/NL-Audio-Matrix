# VB-Matrix engine — analisi REA/Ghidra e avvio headless

Data: 2026-12-22. Cartella di analisi locale (non versionata): `reports/vbmatrix-engine/`.

## Obiettivo

Capire se il motore di VB-Audio Matrix è estraibile come binario separato e ottenere un avvio senza GUI/About per l'integrazione in NL Matrix.

## Risultato

- **Non esiste un motore separato**: il routing engine è dentro `VBAudioMatrix_x64.exe` (e nella variante 32-bit), insieme alla GUI. Non c'è un `engine.exe` o una DLL del motore.
- **Avvio headless ottenuto** con l'exe originale firmato, senza modificare il file su disco: il helper avvia l'exe con `-h` (finestra principale nascosta) e applica in memoria una patch di 5 byte che salta il dialogo `About / Registration` all'avvio. Il motore parte subito, il processo resta in background e non compare nessuna finestra (né About né main).
- Verificato su host con bridge VASIO-8 ↔ VAIO1..4: 4/4 catture PASS; reverse ASIO `in1..in4` RMS ≈ -23 dB; `MainWindowHandle=0`; helper start/stop exit 0 e configurazione utente ripristinata.

## Analisi REA/Ghidra

- Entry `0x1400ab670` → `__tmainCRTStartup` → WinMain `FUN_1400aa500`.
- Parser riga di comando `FUN_140068d20`: `-t` tray, `-m` minimizzata, `-h` hide, `-l"file.xml"` configurazione; `-R` gestito dalla seconda istanza.
- Creazione finestra `FUN_1400aa1c0`: classe `VBAUDIO0Matrix0MainWindow0`; con `-h` scrive `HideMode=1` nel registro e chiama `ShowWindow(hWnd, 0)`. La finestra esiste ma è nascosta.
- Il dialogo About/Registration all'avvio è costruito da `FUN_140072540`, chiamato dal gestore messaggi `FUN_1400a35a0` (via WndProc `FUN_1400a9500`) nel ramo del messaggio custom `0x2000`. Subito dopo la chiamata al dialogo, lo stesso ramo chiama `FUN_140093670` (avvio motore: stringa `Start Audio Engine (in:%i / out:%i / master:%s / SR:%i Hz / buffer: %i smp).`).
- Chiamata da saltare per l'avvio senza About: `CALL 0x140072540` a `0x1400a49dd` (RVA `0xA49DD`, file offset `671197`, byte originali `E8 5E DB FC FF`). La patch runtime scrive 5 NOP (`90 90 90 90 90`).
- Una patch statica sul file fa uscire l'exe con codice 0 (probabile controllo di integrità/footprint); la patch in memoria sull'exe originale funziona. Il helper applica la patch solo se l'hash SHA-256 è quello noto della Matrix standard 1.0.2.6 x64 (`07CFC0432840E86315AEA01D57ADC77207047A46C8B3BA17C8A45EB30B5CCD84`); altrimenti ricade sul clic su `Still Evaluating`.
- Il motore `FUN_140093670` è accoppiato all'oggetto applicazione (`param_1` con offset fino a `0x71454`), ai device, al clock, alla GUI e al message loop: estrarre/ricostruire un motore standalone richiederebbe una reimplementazione molto ampia, non una semplice estrazione.

## File di analisi

- `binaries/` — copia locale di `VBAudioMatrix_x64.exe`, `VBAudioMatrix.exe`, DLL VASIO, `vbregsvr64.exe`; hash in `analysis/binaries-sha256.txt`.
- `analysis/rea-evidence-prior.json` — bundle REA precedente.
- `analysis/decomp-window-1400aa1c0.c`, `decomp-engine-start-140093670.c`, `decomp-about-caller-140072540.c`, `decomp-about-trigger-1400a35a0.c`, `asm-about-trigger-1400a35a0.txt` — decompilati/disassembly salvati.
- `analysis/prior-report.md`, `analysis/vbmatrix-vasio8-vaio4-bridge.xml` — report e config di test.

## Buffer e sample rate in NL Matrix

- Percorso: **Strumenti → Preferenze...**; attivare **Modalità avanzata (sample rate e buffer manuali)** per sample rate/buffer del master e dei device ASIO aggiuntivi; **Buffer del motore** (Low/Balanced/Safe/Avanzate) è indipendente dal buffer ASIO.
- In alternativa: scheda **Dispositivi** → sezione **Scheda audio (master e ASIO aggiuntivi)** con Auto/Manuale per device e `Applica scheda audio`.
- VASIO-8 dichiara un solo buffer disponibile (`availableBuffers: [512]`): il buffer ASIO di VASIO-8 non è personalizzabile; sample rate e buffer del motore (ring) sì. Per un buffer ASIO personalizzato serve un driver che lo esponga.
- Non esiste un unico interruttore "sample rate unificato": si imposta il sample rate del master e quello di ogni device ASIO; impostandoli uguali il rate è unificato. Un pulsante "applica a tutti" può essere aggiunto se necessario.

## Nota licenza

La patch runtime salta il dialogo About/Registration di VB-Audio e usa l'exe originale solo in locale, senza ridistribuirlo. Per distribuire NL Matrix con VB-Matrix integrato o con il dialogo rimosso serve l'autorizzazione di VB-Audio: la licenza donationware non consente di incorporare/ridistribuire il software come parte di un altro prodotto senza permesso. La soluzione qui è per uso personale dell'utente sul proprio PC; non è stata copiata codice VB-Audio in NL Matrix.
