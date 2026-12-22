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

## Ricostruzione ABI VASIO (2026-12-22)

Analisi REA/Ghidra di `vbmatrix_vasio8_driver64.dll` (nome interno `vbvm_asiodriver64.dll`, SHA-256 `AC2A8EF0A08025E93AEB45EECC7E4070E53D434032C673DEA8711468F771B50E`).

### Shared memory

- Nome: `VBVASIOClientV2{33E151FF-AA05-4f03-8285-9444FB933638}` (file mapping creato dal motore, aperto dal driver VASIO con `FILE_MAP_ALL_ACCESS`).
- Header 0x280 byte:
  - `+0x00` magic `0xFE25D632`;
  - `+0x04` uint16 canali input, `+0x06` uint16 canali output (8/8 per VASIO-8);
  - `+0x0c` numero buffer per canale (3);
  - `+0x10` byte regione engine→host (`canali * 3 * 2048 * 4`), `+0x14` regione host→engine;
  - `+0x18` sample rate, `+0x1c` buffer size;
  - `+0x20` tabella client, slot da `0x98` byte;
  - `+0x280` inizio audio: per client `[engine→host][host→engine]`, per canale 3 buffer da 2048 campioni float (stride canale `0x6000`, buffer `0x2000`).
- Slot client: `+0x44` owner, `+0x48` lock, `+0x58` indice output, `+0x5c` indice input, `+0x60` timestamp, `+0x64` stato, `+0x68..0x73` flag input[3], `+0x74..0x7f` flag output[3], `+0x80..0x88` sample rate[3], `+0x8c..0x94` buffer[3].
- Il driver valida rate/buffer/stato dello slot contro il proprio stato negoziato, consuma i buffer input con flag=1 e produce buffer output con flag=1; il server deve pubblicare il formato e rifornire i flag.

### Implementazione NL Matrix

- `app/src/vasio_host.h/.cpp`: `VasioHost` crea la mappatura, scrive l'header (rate/buffer scelti da NL Matrix), pubblica il formato negli slot e scambia audio a 8 canali (o N) tramite i triple buffer.
- `app/src/vasio_host_test.cpp`: generatore 1 kHz a 0.25 su tutti gli 8 canali; `app/src/asio_probe.cpp`: host ASIO di diagnostica che apre `VB-Matrix VASIO-8` e misura il callback.
- Verifica host: `open error: (none)`, `opened=1`, `8 in / 8 out`, `48000/512`, `callbacks=387` in 2 s, `inputRms=0.176338` (atteso 0.25/√2 = 0.176777): il driver VB-Matrix VASIO-8 ha ricevuto audio reale dal server NL Matrix senza processo VB-Matrix.
- Evidenza log: `reports/vbmatrix-engine/tests/vasio-host-final.log`; decompilati in `reports/vbmatrix-engine/analysis/`.

### Integrazione nel router NL Matrix (2026-12-22)

- Config: blocco top-level `vasio` (`inputs`, `outputs`, `sampleRate`, `bufferSize`, `clients`).
- Nuovi tipi: sorgente `vasio-in` (canali `channels[]` = canali ASIO dal host verso NL Matrix) e destinazione `vasio-out` (`channels[]` = canali NL Matrix verso il host).
- `RouterCallback` chiama `VasioHost::pullFromHost` all'inizio del blocco e `pushToHost` alla fine; il buffer VASIO è quindi un device virtuale del grafo, senza processo VB-Matrix.
- Test con grafo `independent` (nessun master ASIO) e host ASIO esterno `NLMatrixAsioProbe` collegato a `VB-Matrix VASIO-8`:
  - andata NL → VASIO → host: `inputRms=0.177909` (tono test 0.25, atteso 0.176777);
  - ritorno host → VASIO → NL → VASIO → host: `loopRms=0.0712169` (tono host 0.1, atteso 0.070711);
  - telemetria router: `vi1` RMS -22.96 dB, `vo2` RMS -22.96 dB.
- Config di test: `reports/vbmatrix-engine/tests/router-vasio-bridge.json`; log `reports/vbmatrix-engine/tests/router-bridge3.telemetry.log`.

### VAIO: trasporto e loopback (2026-12-22)

- `vbmatrixvaio64_win10.sys` (SHA-256 `1FD650A0C23317D1055AB14AA074D66F5013393926F220B3B3844D0307AC310C`) è un miniport PortCls/WaveRT; non espone un IOCTL privato evidente.
- Test `NLMatrixEndpointCheck --verify-pair --render "VBMatrix In 1..." --capture "VBMatrix Out 1..."` senza motore VB-Matrix: **FAIL**, cattura silenziosa (181920 frame, ampiezza 0). Gli endpoint VAIO In (render) e Out (capture) non sono collegati internamente di default.
- L'inizializzazione del driver legge da `HKLM\SOFTWARE\VB-Audio\MultiCable`: `VBMatrixVAIO` (capacità), `VBMatrixVAIO_SR` (sample rate), `VBMatrixVAIO_VolCtl`, `VBMatrixVAIO_LoopBack`, `VBMatrixVAIO_Latency1..8`. Il flag `VBMatrixVAIO_LoopBack` abilita un percorso interno (flag 4 passato a `FUN_140004538`).
- Sul host `VBMatrixVAIO_LoopBack` non è presente. Ipotesi da verificare in VM: impostandolo a 1 (e riavviando il driver) il pair In→Out potrebbe funzionare via WASAPI senza motore. Da testare in VM, non sul host.
- Decompilato: `analysis/decomp-vaio-registry-14001f3f0.c`.

- **Test VM `VBMatrixVAIO_LoopBack=1` (2026-12-22)**: impostato il valore in `HKLM\SOFTWARE\VB-Audio\MultiCable`, VM riavviata, `NLMatrixEndpointCheck --verify-pair` In 1 → Out 1: **FAIL** (182400 frame, ampiezza 0). Il solo flag non abilita il percorso In→Out; serve analizzare `FUN_140004538` e il trasporto kernel del driver. Registro VM ripristinato (chiave eliminata), VM arrestata.

- **Correzione coda VASIO (2026-12-22)**: `pushToHost` ora scrive un solo blocco per chiamata, all'indice di scrittura del driver, invece di riempire tutti i buffer liberi con lo stesso blocco (che ripeteva l'audio). Verifica: probe `callbacks=187` in 2 s (≈93,5/s, atteso 93,75 a 48k/512), `inputRms=0.177909` con il generatore 0.25; cattura CABLE Output del tono VASIO migliorata da 0.0006 a 0.0363 (500 Hz). Resta un divario di ampiezza nella cattura esterna da investigare.

- **VAIO con configurazione completa (2026-12-22)**: impostati in VM `VBMatrixVAIO=4096`, `VBMatrixVAIO_SR=48000`, `VBMatrixVAIO_Latency1..8=1536`, `VBMatrixVAIO_LoopBack=1`, poi reset della VM. `--verify-pair` In 1 → Out 1: **FAIL** (181920 frame, ampiezza 0). Il flag LoopBack alloca un buffer extra ma non collega In→Out: l'iniezione sull'endpoint di cattura VAIO richiede il trasporto del motore/driver. Dopo tre tentativi (pair diretto, solo LoopBack, configurazione completa) il percorso VAIO user-mode è da considerarsi bloccato senza ulteriore RE kernel o autorizzazione VB-Audio.

- **Tutte le varianti VASIO verificate (2026-12-22)**: `VasioHost` accetta il nome mapping della variante (case-sensitive, come nelle stringhe del driver). Con `NLMatrixAsioProbe` e generatore 0.25:
  - VASIO-8 `VBVASIOClientV2{33E151FF-AA05-4f03-8285-9444FB933638}`: 8/8, 48000/512, `inputRms=0.177909`;
  - VASIO-64A `VBVASIOClientV2{3C3ABA66-472F-4821-AF80-7DFFC42E5B29}`: 64/64, 48000/512, `inputRms=0.177909`;
  - VASIO-64B `VBVASIOClientV2{C5B83477-205F-4f5e-92D6-43F994A54E36}`: 64/64, 48000/512, `inputRms=0.177909`;
  - VASIO-128 `VBVASIOClientV2{1727F366-E695-45c5-AEF3-441A3A4C5719}`: 128/128, 48000/512, `inputRms=0.177909`.
- Il nome della file mapping è **case-sensitive**: usare esattamente la stringa del driver (es. `45c5`, `4f5e` minuscoli) altrimenti il driver crea una propria mappatura con i default del registro (44100/512, nessun audio).

- **Coda pull VASIO (2026-12-22)**: `pullFromHost` consuma un solo buffer per chiamata all'indice di lettura del driver (come il push), invece di sovrascrivere la destinazione con tutti i buffer pronti. Aggiunto l'argomento durata al probe ASIO. La cattura CABLE Output di un tono proveniente da VASIO resta bassa (~0.01) mentre un tono test diretto del router viene catturato pieno (~0.25): il livello RMS VASIO è corretto, quindi il residuo è di coerenza/timing dei blocchi, da approfondire.

- **Diagnosi rate pull VASIO (2026-12-22)**: con pull ordinato a un blocco per chiamata e silenzio in underrun, la cattura CABLE Output del tono VASIO risulta nulla; a 44100 Hz (header e grafo) il probe apre a 44100/512 ma il problema resta. I callback VASIO (~77/s su 6 s) sono meno dei blocchi del grafo (93,75/s a 48k/512), quindi il lato pull ha un disallineamento di clock/periodo che richiede un adattatore di rate o un clock guidato da VASIO. Il lato push (NL → ASIO host) resta pulito (RMS 0.177909).

- **Tentativo FIFO pull VASIO (2026-12-22)**: implementata una FIFO ordinata per assorbire i burst del driver. Il tentativo è stato **annullato**: con la FIFO il percorso pull non consegnava più audio (`asioIn1` silenzioso) e il router andava in access violation per lo stato FIFO non inizializzato; dopo la correzione dell'inizializzazione l'audio restava assente. Codice ripristinato a `ea52eaa`. Il problema di rate/clock del pull richiede un adattatore SRC o un clock guidato da VASIO, non una semplice FIFO.

- **SRC sul pull VASIO (2026-12-22)**: `VasioHost::pullBlock` restituisce un blocco quando disponibile; il router drena i blocchi VASIO in un `MatrixRing` e li legge con `MatrixRateConverter` al rate del grafo. Risultato: `asioIn1` torna a 0.1 RMS (prima silenzioso), telemetria con contatori `vasioPulledBlocks`/`vasioEmptyPulls` (pulled 410, empty 871 su ~9 s). La coerenza del tono alla cattura CABLE Output resta limitata (ampiezza ~0.0136): il rate reale dei blocchi VASIO è inferiore al rate del grafo e un tentativo di stimarlo dai contatori è stato peggiore (annullato). Serve un clock VASIO o una misura di rate più affidabile.

- **Contatori push/pull VASIO (2026-12-22)**: aggiunti `vasioPushedBlocks`/`vasioPushSkips` alla telemetria. Misura su ~10 s: pulled 474, pushed 478, skips 3582, callbacks grafo 1015. Il driver consuma/produce ~48 blocchi/s in media (inclusi i periodi senza host ASIO); durante il probe il rate è ~80/s contro ~94/s del grafo. Una stima adattiva del rate basata sui contatori è stata provata due volte: la prima diluita dai periodi idle (24 kHz, errata), la seconda finestrata sui soli blocchi attivi ma ancora instabile (ampiezza CABLE ~0.008): annullata. Il converter resta a rate nominale (ampiezza ~0.0136).

- **FIFO di push VASIO (2026-12-22)**: il grafo accoda i blocchi in una FIFO da 8 e li rispecchia in tutti i buffer condivisi liberi, mantenendo pieno il ring del driver. Verifica host+probe: `callbacks=189` in 2 s (≈94,5/s, pari al grafo, prima ~64-80/s) e `inputRms=0.177909`. La cattura CABLE del tono resta bassa (~0.007) anche bypassando il converter adattivo: il residuo non è il converter né il rate dei blocchi, ma lo scambio/cattura esterno.

- **Diagnosi coerenza VASIO a bassa frequenza (2026-12-22)**: probe con tono 20 Hz (argomento frequenza aggiunto al probe). Cattura CABLE Output: 286560 frame, 0 discontinuità, 0 errori timestamp, ma ampiezza del tono 0.0052855. Telemetria router: `cableRender` channels [0.1,0.1], `dropped=0`, `writes=4482`, `ringFill=7353` su target 7200. Quindi il livello e il render sono corretti; la perdita è di **coerenza spettrale** nello scambio VASIO (jitter/ripetizioni a livello di blocco), non di ampiezza RMS.

- **VASIO coerente e clock asincrono (2026-12-22)**: il server VASIO ora pubblica il formato slot all'avvio, scambia solo con i client attivi (`owner != 0`), riempie i buffer di input nell'ordine di lettura del driver e usa una FIFO con prefetch (target 150 ms) sul lato pull. Con il probe ASIO già avviato, la cattura CABLE Output di un tono VASIO a 500/540 Hz misura ampiezza 0.0998/0.0998, RMS 0.07068 e min/max 0.0999: il percorso VASIO è coerente. Il flag `pass=false` dell'analizzatore `--observe-capture` dipende solo da `startupTransient` (la cattura parte a stream già attivo), non dal segnale.
- **VAIO analisi kernel approfondita (2026-12-22)**: `VBMatrixVAIO_LoopBack` (stringa 0x1400244f0) viene letto in `FUN_14001f3f0` in `local_164`; se non zero alloca un terzo buffer per canale (`plVar4[2]`, `FUN_14000103c`) e passa il flag 4 a `FUN_140004538`; `FUN_14001e6bc` libera i buffer. Non esiste un percorso di copia diretto dal buffer extra verso l'endpoint di cattura: il flag alloca memoria ma non collega In→Out senza il motore/stream PortCls. Confermato dal test VM con configurazione registro completa (ampiezza 0).

- **VAIO WASAPI loopback (2026-12-22)**: testato anche il loopback WASAPI dell'endpoint render `VBMatrix In 1` con il router NL Matrix; `vaioLoop` resta a RMS 0 e la cattura CABLE è silenziosa. Il driver VAIO non espone un percorso di loopback utente né su `VBMatrix Out` né sul render. Dopo l'analisi kernel e i test VM, VAIO richiede il motore/stream PortCls o integrazione VB-Audio.

- **VAIO bridge user-mode (2026-12-22)**: scoperti gli IOCTL KS del driver VAIO: `0x222010` (modalità/loopback), `0x222054` (mappa buffer1/buffer2 per canale), `0x222058` (flag per-canale). I path KS sono `\\?\root#media#0000#{6994ad04-...}\vbmatrixvaio2022_inN_wave...` e `..._outN_wave...`. `NLMatrixEndpointCheck --vaio-bridge` (mappa render buffer1 + capture buffer2 e copia) su host: `PASS_WITH_STARTUP_TRANSIENTS`, ampiezza 0.1000, crosstalk < -140 dB. Nel router aggiunti i tipi `vaio-in` (legge buffer1 di VBMatrix In) e `vaio-out` (scrive buffer2 di VBMatrix Out); con endpoint companion `render` su VBMatrix In e `capture` su VBMatrix Out, il bridge completo nel grafo passa un tono 1000/1040 Hz con ampiezza 0.1236/0.1238 e RMS 0.1244 (test source 0.25). Il solo `vaio-out` senza lato render attivo non è sufficiente: VAIO va usato come coppia In/Out.

- **UI e preset VAIO (2026-12-22)**: aggiunti i tipi `VAIO In`/`VAIO Out` nella UI Matrix con selezione canale 1..8; il profilo salva `driverEndpoint` (0-based) e il router lo usa come `vaioChannel` (fallback). Nuovo preset `vaio_allinone_matrix.json` con sorgente `vaio-in` su VBMatrix In 1, destinazione `vaio-out` su VBMatrix Out 1 e companion espliciti `render`/`capture` per tenere attivi gli stream. Smoke test router: tutti i nodi VAIO online, grafo a 48000/512.

- **VAIO auto-coppia e loopback nativo (2026-12-22)**: i tipi `vaio-in`/`vaio-out` ora vengono espansi in NL Matrix in endpoint nativi: `vaio-in` → `capture` su `VBMatrix Out N`, `vaio-out` → `render` su `VBMatrix In N`, più una coppia nascosta di enabler `__vaio_enable_in/out_N` (bridge KS condiviso, companion automatici) e la relativa rotta. L'audio passa nel loopback interno del driver, non più copiato a mano nei ring. Il preset `vaio_allinone_matrix.json` usa solo i tipi VAIO e non richiede più companion espliciti. Test host: 999.75/1040.25 Hz, ampiezza 0.122/0.094, RMS 0.124. VM: 999/1039.75 Hz, amp 0.014/0.016, RMS 0.083 (gating VM ancora presente).

- **Fallback automatico VAIO (2026-12-22)**: se il canale VAIO non è disponibile (endpoint `VBMatrix In/Out` assenti o bridge KS non apribile), il router ripiega automaticamente su `CABLE Input (VB-Audio Virtual Cable)`: `vaio-in` diventa un `loopback` su CABLE Input, `vaio-out` diventa un `render` su CABLE Input. È configurabile con `fallbackEndpoint`; il preset `vaio_allinone_matrix.json` lo imposta. Test con canale VAIO non valido: cattura CABLE 1000/1040 Hz, ampiezza 0.249, RMS 0.1765.
