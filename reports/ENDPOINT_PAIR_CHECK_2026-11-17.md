# NLMatrixEndpointCheck: endpoint reali e verifica coppia

Data: 2026-11-17 (Europe/Rome).

## Implementazione

Nuovo sorgente `app/src/endpoint_pair_check.cpp`; target nativo Windows `NLMatrixEndpointCheck`, senza JUCE o ASIO. Build ripetibile dalla radice:

```powershell
pwsh -NoProfile -File tools/build-app.ps1 -Targets NLMatrixEndpointCheck -Reconfigure
```

La build Release è riuscita. Eseguibile: `app/build/NLMatrixEndpointCheck.exe`.

- `--list`: ID persistente, friendly name e direzione degli endpoint attivi.
- `--probe [--endpoint "nome esatto o ID"]`: formato mix corrente (canali/rate/PCM-float/valid bit/mask), periodi, sessioni attive. Non inizializza o avvia stream audio.
- `--verify-pair --render "nome esatto o ID" --capture "nome esatto o ID" [--seconds 1..30]`: stream WASAPI shared render e capture distinti; nessun flag loopback. Toni diversi per canale, ampiezza 0.1 (-20 dBFS), priming silenzioso e fade, campioni soltanto in RAM, uscita JSON e codice 0 PASS / 2 FAIL / 1 errore.
- `--observe-capture --capture "nome esatto o ID" --seconds 3 --base-frequency 1000 --frequency-step 40 --expect-level 0.25`: osserva un renderer esterno, per esempio il router NL; non scrive audio. Frequenza attesa per canale = base + step * indice0. Livello è ampiezza sinusoidale lineare; PASS richiede ±20% e altri toni sotto -35 dB. `--expect-level 0` verifica silenzio con RMS <0.0001 e peak <0.001. Rifiuta sessioni capture attive di altri processi; non controlla il render perché il renderer esterno è previsto. I primi 250 ms di avvio capture sono esclusi dall'analisi. Build di questa estensione riuscita.
- Nessun nome di prodotto o endpoint terzo è codificato nel sorgente. Nome ambiguo rifiutato, ID preferito.
- Guardie prima dell'inizializzazione e prima di Start: rifiuto se inventario sessioni non disponibile o sessioni audio attive di altri processi. `--allow-active` esiste come override esplicito e non è stato usato.
- Mix format supportati: float32/64, PCM 8/16/24/32, valid bit nei container PCM estesi. Nessuna modifica del formato predefinito del dispositivo.
- Limiti diagnostici documentati: 1–30 secondi; buffer capture massimo 256 MiB; lavoro massimo di analisi 120 milioni di campioni-proiezione; almeno 0.5 secondi di analisi; spettro disponibile sufficiente per separare toni di almeno 17 Hz. Queste sono guardie dello strumento, non limiti del routing engine.
- La verifica richiede uguale numero di canali mix render/capture per provare l'identità di ogni canale. Non cambia il formato Windows per ottenere altri canali.
- Analisi per canale: RMS, peak, correlazione Hann con frequenza attesa ±2 Hz, stima frequenza in passi di 0.25 Hz, interferenza degli altri toni. PASS richiede ampiezza >0.03, RMS >0.01, peak <0.99, altri toni sotto -35 dB relativi, nessun overflow/discontinuità/starvation e tutti i frame render trasmessi.

La stima della frequenza è una ricerca locale attorno al tono noto, non uno spettrometro generale. Il test identifica una coppia funzionante e la mappa canali; non certifica latenza assoluta, drift a lungo termine o un client remoto reale. Le sessioni possono cambiare dopo il secondo controllo: la guardia riduce la finestra, non ne promette l'assenza.

## Prova host senza audio

Eseguito `--probe` (exit 0), JSON in `reports/rea-vbcable-20261117/endpoint-probe.json`. Queste sono osservazioni del tool nativo NL, non Evidence REA.

Rilevati 21 endpoint attivi. Tra questi:

| Dispositivi | Quantità | Mix format | Sessioni attive di altri processi |
| --- | ---: | --- | --- |
| `CABLE Input` render + `CABLE Output` capture | 2 | 48000 Hz, stereo float32 | 0 su entrambi |
| `VBMatrix In 1..8` render | 8 | 48000 Hz, stereo float32 | 0 |
| `VBMatrix Out 1..8` capture | 8 | 48000 Hz, stereo float32 | 1 su Out 1; 0 su Out 2..8 |

Gli ID esatti sono nel JSON. Il numero di canali sopra descrive il formato mix corrente di Windows: non dimostra il massimo supportato dal driver.

`--probe` riporta `audioStarted:false`. Nessun driver/installazione, default Windows, proprietà endpoint o configurazione VB-Matrix modificati.

Verificati anche i rifiuti CLI prima di avviare audio: modalità multiple exit 1; `--allow-active` in modalità list exit 1; nome endpoint inesistente in list exit 3; durata zero exit 1. I JSON relativi sono nella stessa cartella evidenze.

## Prova con audio: render → driver → capture

Dopo autorizzazione del coordinatore, eseguite due verifiche distinte da tre secondi sulla coppia CABLE esistente e inattiva. Nessun `--allow-active`; recheck sessioni anche prima di Start; nessun output fisico o ASIO selezionato. Seconda prova con ID esatti dopo chiusura e riapertura dei due stream mediante nuovo processo.

| Prova | Canale | Hz attesi/rilevati | Ampiezza tono | RMS | Altri toni dB | Risultato |
| --- | ---: | --- | ---: | ---: | ---: | --- |
| Baseline | 1 | 337 / 337 | 0.0979836521 | 0.0652277283 | -102.47 | PASS |
| Baseline | 2 | 548 / 548 | 0.0979835300 | 0.0652302970 | -103.24 | PASS |
| Riapertura | 1 | 337 / 337 | 0.0999852224 | 0.0707104656 | -104.52 | PASS |
| Riapertura | 2 | 548 / 548 | 0.0999824129 | 0.0707106376 | -99.90 | PASS |

Entrambe: 181920 frame acquisiti, 96000 analizzati, 0 discontinuità capture, 0 errori timestamp, 0 starvation render, 0 overflow, exit 0. Formato mix: 48000 Hz, stereo float32. `loopback:false`: si tratta del vero endpoint capture, non della cattura WASAPI del solo render.

Evidenze JSON in `reports/rea-vbcable-20261117/`:

- `cable-render-preflight.json` e `cable-capture-preflight.json`: 0 sessioni attive prima del test.
- `cable-pair-3sec.json`: baseline.
- `cable-pair-reopen-3sec.json`: nuova apertura dopo chiusura completa della prima prova.
- `cable-postflight.json`: capture tornato a 0 sessioni attive.

Hash dell'eseguibile che ha svolto queste prove, prima dell'estensione observe: `f091ea80a1be4907d60921b28f7049396691162f72326a133c4fc30c3e405e78`.

Questo PASS prova il driver VB-CABLE già installato e il client WASAPI generico. Non include ancora il motore NL, fader/mute/mix-minus o un client remoto. `--observe-capture` è stato aggiunto per permettere quei test indipendenti senza confondere il tono interno dello strumento con l'output del motore NL.

VBMatrix Out 1 risultava occupato: nessuna prova su quella coppia. Le coppie VBMatrix apparentemente inattive non sono state considerate automaticamente passthrough: il routing corrente del relativo motore potrebbe inviare i toni a un dispositivo fisico. Nessuna prova audio su VBMatrix eseguita, nessuna modifica al suo routing.

## Aggiornamento: verifiche strict e identità del driver host

I due PASS sopra usavano il primo eseguibile e verificavano tono/mappa/ampiezza, senza residuo di fase. Non dimostrano continuità di fase. Il checker successivo aggiunge:

- `--verify-pair --base-frequency 1000 --frequency-step 40`: A/B nativo con gli stessi toni del router, con predittore di fase e finestre da 200 ms sull'intero segnale conservato in RAM.
- `--observe-capture --settle-ms N`: default originale 250 ms; l'harness usa esplicitamente 1000 ms e riporta startup separato da steady. Nessuna ulteriore estensione del warmup dopo un errore steady.
- `--additional-base-frequency Hz`: modello di continuità di ordine quattro per una somma di due sinusoidi note; il tono aggiuntivo intenzionale non viene scambiato per discontinuità.

Una successiva A/B nativa di 8 secondi, senza router/JUCE, ha rilevato un salto destro a **3.55802083 secondi**, residuo peak **0.189948087**, due residui oltre 0.002; sinistro senza residui grandi. Writer starvation, capture discontinuity flag e timestamp error risultano tutti 0. Stato strict: **FAIL**. Dati: `rea-vbcable-20261117/native-pair-1000-1040-8sec-strict.json`.

Il minimo di finestra 0 riportato in quella run include il priming silenzioso: il cercatore di inizio segnale ha trovato campioni non nulli prima del nuovo tono. Non viene usato come prova di un difetto steady. Il residuo a 3.558 s è invece molto oltre il priming. Il fatto che anche il percorso nativo lo osservi esclude una causa esclusivamente nel router/JUCE, ma non attribuisce ancora il salto in modo esclusivo al kernel driver: posizioni device/QPC e un'osservazione continua restano ulteriori strumenti diagnostici possibili.

Il servizio host `VBAudioVACMME` punta a `C:\Windows\System32\drivers\vbaudio_cable64_win7.sys`, 41192 byte, SHA-256 `c7f3be383c81ab9aa642479f95872e40e19a4cfd72d4c8d7de80abc11b713e21`. PnP: `oem133.inf`, versione **1.0.3.5 del 2014**. Il file è identico alla variante Win7 legacy contenuta nel pacchetto e ha Authenticode `Valid`, firmatario Vincent Burel. `Win32_PnPSignedDriver.IsSigned` restituisce false: è conservato come osservazione CIM, non come verdetto che prevalga sulla verifica file Authenticode.

Questa identità è diversa dal driver Win10 3.3.1.7 (`f013...31d5`) analizzato staticamente. Nessun risultato runtime del vecchio host è attribuito al nuovo driver. Tre file `installed-cable-driver-cim.json`, `installed-cable-service-cim.json`, `installed-cable-file-identity.json` conservano i dati read-only. Nessun aggiornamento driver eseguito.

Build usata per l'A/B host legacy: SHA-256 `c83b25596405f1b2b10f3bd50e6edde7e80d6cfb252bce0fc4fef6b5c98cd438`. Per i test del motore e i FAIL conservati vedere [SIGNED_ENDPOINT_ROUTE_2026-11-17.md](SIGNED_ENDPOINT_ROUTE_2026-11-17.md).

## Contratto native startup/steady corretto dopo la prova VM moderna

La prova VM con driver moderno in `reports/vm-standard-audio/20261117-modern-cable-parallel-v2/collected/evidence/native-pair-strict.json` ha mostrato **zero residui grandi** su entrambi i canali, 392633 frame di continuità analizzati, nessuna starvation o flag discontinuità. L'esito globale era però FAIL a causa del minimo di finestra 0 durante il priming, incluso dal cercatore di inizio segnale. Tale FAIL e l'aggregato v2 rimangono immutati.

Corretto il contratto del solo checker nativo: `--verify-pair` ora accetta un intervallo **esplicito** `--settle-ms 1000`, senza cambiare il default storico. Le misure steady iniziano da `max(onset + 100 ms, settleMs)` e terminano a fine segnale meno 100 ms. Startup non viene eliminato: il JSON riporta RMS, peak, residui e loro istante, finestre da 200 ms e minimo anche se 0. `intentionalPrimingSeconds` distingue il pre-roll silenzioso prodotto deliberatamente. `status` può essere `PASS_WITH_STARTUP_TRANSIENTS`; `steadyPass` descrive soltanto l'intervallo steady. La qualificazione startup può quindi includere il priming intenzionale, senza attribuirlo a un difetto del driver.

Soglie invariate: ampiezza >0.08, RMS >0.05, crosstalk <−35 dB, residui oltre 0.002 vietati, finestre steady >0.08, zero starvation/flag discontinuità. Un salto a 3.558 s resta interamente nell'analisi steady con settle 1 s. Verifica sintetica offline con salto di 480 frame a quell'istante: due residui grandi, peak 0.188711, mentre la sinusoide continua produce zero residui grandi. Non è il replay di PCM archiviato: i campioni reali non vengono persistiti. Evidenza: `rea-vbcable-20261117/native-settle-steady-guard-check.json`.

Build host del checker aggiornata e riuscita, SHA-256 **`facc925e550363ad000a753bec76fa3ef0a1fea68546fe2e7d2205100efc56a5`**. CLI help, rifiuto di settling che lasci meno di 500 ms e selezione endpoint esatto inesistente verificati senza avviare audio host. La nuova prova nativa nel guest viene eseguita dal coordinatore separatamente, conservando tutte le precedenti evidenze.
