# Router NL → endpoint installato → capture indipendente

Data: 2026-11-17 (Europe/Rome). Harness: `tools/Test-SignedEndpointRoute.ps1`.

Lo script richiede endpoint render/capture espliciti. Prima di trasmettere verifica entrambe le sessioni inattive, risolve endpoint e formati correnti, configura soltanto due sorgenti sintetiche e un render WASAPI. Nessun device ASIO o fisico selezionato, nessuna installazione o impostazione Windows modificata. Configurazioni atomiche e cleanup dei soli processi router avviati dallo script.

La capture indipendente è `NLMatrixEndpointCheck --observe-capture`: nessun loopback e nessun invio da parte del checker. Configurazione: grafo indipendente 48000 Hz/256, locale 1000/1040 Hz a 0.10, ritorno sintetico 1700/1740 Hz a 0.10. Entrambe le sorgenti hanno una rotta esplicita al send; il mix-minus esclude `return`.

Esecuzione host autorizzata sulla coppia esistente `CABLE Input (VB-Audio Virtual Cable)` → `CABLE Output (VB-Audio Virtual Cable)`. La coppia risultava inattiva ai controlli. Nessuna prova su VBMatrix, il cui routing non è stato modificato.

## Primo tentativo: FAIL conservato

Directory: `reports/signed-endpoint-route/20261117-014855-492-fee0af87/`.

Baseline: RMS corretto, 0.070711 per canale, ma ampiezza coerente del tono destro a 1040 Hz pari a 0.078691, sotto la soglia minima 0.08. Capture discontinuity flag: 0; telemetry engine healthy e nessun writer underrun. L'harness si è fermato alla prima fase fallita e ha chiuso il proprio router.

Analisi del sorgente ha rilevato `RenderCallback` con bypass del SRC adattivo per sample rate nominalmente uguali: contrasta con clock di grafo e WASAPI indipendenti. La correzione successiva mantiene sempre il converter adattivo; è stata implementata e verificata dall'altro worker. Questa è una correzione reale del prodotto; non equivale da sola alla prova che ogni disturbo osservato provenisse esclusivamente da quel bypass.

## Secondo tentativo dopo correzione: parziale, FAIL conservato

Directory: `reports/signed-endpoint-route/20261117-015240-565-a1d14b5a/`.

Router SHA-256: `cdcd73ffb9a169472d2abbd65db43380352b6944721c10d81b462c70c6fd5f98`.

| Fase | RMS medio | Risultato |
| --- | ---: | --- |
| Baseline N−1 | 0.07060722925 | PASS |
| Gain −12 dB | 0.01773533320 | PASS |
| Mute | 0 | PASS |
| Unmute | 0.07060618035 | PASS |
| Mix completo, misura locale | 0.09972409125 | PASS |
| Mix completo, misura ritorno | 0.09972259130 | FAIL |

Le prime fasi pure verificano anche la continuità sul capture completo tramite residuo della ricorrenza sinusoidale e ampiezza in finestre da 200 ms. La misura del mix completo contiene intenzionalmente due toni per canale: quel residuo non può essere interpretato con la sola formula monofrequenza.

Nella fase ritorno, canale sinistro: tono 1700 Hz ampiezza 0.097899, minimo finestra 0.099382. Canale destro: tono 1740 Hz ampiezza coerente 0.076115, minimo finestra 0.058762, residuo peak 0.230577. RMS complessivo corretto, 0 capture discontinuity flag e nessun errore writer nella telemetria. L'harness si è fermato senza eseguire le fasi successive.

Ogni fase del primo harness riapre il client capture. Un cambio del cursore o assestamento del driver quando un consumer si apre mentre il producer resta attivo è una possibile spiegazione, non una causa dimostrata. Non sono state ridotte le soglie per far passare la prova. Aggiunti al checker diagnostici per localizzare nel tempo il massimo residuo e la finestra di ampiezza minima; alla scrittura iniziale di questo report il relativo ultimo incremento non è ancora stato compilato/eseguito.

## Copertura ancora aperta

La regressione completa non è PASS: ripristino N−1, arresto/silenzio, riavvio 44100→48000 e soak non risultano eseguiti in queste run perché lo script interrompe al primo errore. Il driver puro aveva superato le due verifiche di tono/mappa `--verify-pair` descritte in `ENDPOINT_PAIR_CHECK_2026-11-17.md`; quelle prime verifiche non misuravano ancora il residuo di fase, perciò il loro PASS non dimostra assenza di salti di fase.

La ricorrenza aggiunta è stata controllata offline con due segnali aventi lo stesso RMS: il tono continuo produce zero residui grandi; un salto di fase di 1.4 radianti produce due residui grandi e peak 0.108898, pur mantenendo RMS 0.070710678. Evidenza: `reports/rea-vbcable-20261117/offline-phase-residual-check.json`. Questa verifica matematica non è una nuova prova audio host.

## Localizzazione temporale e verifica startup separato

Run `reports/signed-endpoint-route/20261117-015549-618-43f015ad/`: baseline PASS, gain FAIL alla verifica della continuità. Salto destro a **0.353 secondi** dalla riapertura capture, oltre i 250 ms inizialmente esclusi. Il livello e RMS erano corretti. Telemetria: scheduler missed 0, frame deficit −252..10, max gap 6.483 ms. La precedente run dopo fix aveva 242 campioni METERS, scheduler missed sempre 0, frame deficit −264..18, max gap 6.559 ms e nessuna riga unhealthy. Non emerge una correlazione con un salto del scheduler.

Su indicazione del coordinatore, aggiunto `--settle-ms` al checker (default originale 250 ms) e impostato esplicitamente **1000 ms** nell'harness, separando startup e steady. Le soglie di ampiezza/RMS/continuità sono rimaste identiche. Nuovi campi per ciascun canale riportano i residui startup e steady con istante del picco, finestra di ampiezza minima e copertura. Per il mix completo il parametro `--additional-base-frequency` usa il predittore di ordine quattro delle due sinusoidi note: il secondo tono legittimo non viene confuso con un salto di fase.

Run `reports/signed-endpoint-route/20261117-015909-996-3bead666/`: **FAIL**, baseline steady destro con picco del residuo **0.0741604 a 2.583 secondi**, due residui grandi, RMS 0.0706046 e ampiezza del tono 0.0897353. Startup separato contiene un altro salto a 0.073 secondi. Il disturbo non è dunque spiegato dal solo startup entro il primo secondo; non è stato aumentato ulteriormente il warmup. Fasi successive non eseguite.

Il possibile salto comune di 480 frame/10 ms è un'inferenza: corrisponde a un numero intero di cicli per 1000/1700 Hz e non per 1040/1740 Hz, spiegando perché il sinistro può nasconderlo. Le registrazioni di posizione device/QPC o una prova nativa con gli stessi toni e predittore sono necessarie per attribuirlo al driver, al producer o alla capture. Nessuna attribuzione esclusiva dimostrata.

## A/B nativo strict e distinzione driver legacy/moderno

Eseguito successivamente `--verify-pair` nativo con frequenze **1000/1040 Hz**, durata **8 secondi**, nessun router o JUCE attivo. JSON: `reports/rea-vbcable-20261117/native-pair-1000-1040-8sec-strict.json`. Il nuovo controllo di continuità registra sul destro un salto a **3.55802083 s**, residuo peak **0.189948087**, due residui >0.002; sinistro peak 0.0000343323 e zero residui grandi. Nessun writer starvation, flag discontinuità capture o errore timestamp. **FAIL strict** anche in questo percorso nativo. La causa non è esclusivamente il router/JUCE; non è stato dimostrato se il salto provenga dal driver, dall'audio engine di Windows o da un problema nel client indipendente. Nessuna sostituzione del backend proposta come cura senza evidenza.

Il minimo di finestra 0 della run nativa include priming silenzioso perché il cercatore di inizio segnale vede campioni non nulli preesistenti prima del nuovo tono. Questa limitazione è esplicita e quel minimo non viene interpretato come dropout steady. Il salto di fase a 3.558 s rimane separato e molto oltre il priming.

Lettura read-only di PnP/servizio/file ha identificato il driver effettivo del PC:

- `VBAudioVACMME`, running, percorso `C:\Windows\System32\drivers\vbaudio_cable64_win7.sys`.
- PnP `oem133.inf`, **versione 1.0.3.5 del 2014**, dispositivo `ROOT\MEDIA\0002`.
- File 41192 byte, SHA-256 `c7f3be383c81ab9aa642479f95872e40e19a4cfd72d4c8d7de80abc11b713e21`, identico alla variante Win7 nel pacchetto locale.
- Authenticode del file `Valid`, firmatario Vincent Burel. Il campo CIM `IsSigned:false` è conservato separatamente e non è una prova sufficiente di firma assente.

Il nuovo pacchetto contiene invece la variante Win10 **3.3.1.7 del 2024**, SHA-256 `f01344602472f1b527de5ee98f18987c03db48fea444e457d061e937f1d531d5`, con firma valida già osservata. **Non è il driver testato sul PC.** Nessuna prova di continuità della variante moderna è stata eseguita e nessuna installazione/aggiornamento è stato tentato. Evidenze: i tre JSON `installed-cable-*.json` nella cartella `reports/rea-vbcable-20261117/`.

Dopo questa distinzione, il coordinatore ha fermato ulteriori test audio del driver legacy. Il codice app e le regressioni offline possono essere compilati/verificati separatamente, ma la catena host completa non deve essere descritta come tutta funzionante o priva di dropout. Il nuovo driver richiede la procedura e l'autorizzazione esplicita previste per cambiare driver sul PC di lavoro; non sono state inferite dall'autorizzazione ai test user-mode.

## Guest Win11 moderno: 13 fasi NL e vecchia GUI verificate

L'utente ha successivamente autorizzato il playground VMware. Il coordinatore ha mantenuto separato il PC di lavoro e ha trovato nel guest il driver moderno già presente. Evidenze raccolte e lette da questo worker:

- `reports/vm-standard-audio/20261117-modern-cable-parallel-v2/collected/evidence/nl-route/summary.json`: **13/13 fasi PASS**, stato **PASS_WITH_STARTUP_TRANSIENTS**, settle esplicito 1000 ms.
- `.../legacy/summary.json`: **12/12 check PASS**, inclusa vecchia GUI Quick Connect → driver → capture indipendente, nessun processo engine residuo e preferenze/profili preservati. Il selftest completo della vecchia GUI è stato omesso esplicitamente per non aprire routing operatore salvato; il check coordinato documenta tale limite.
- `.../summary.json`: aggregato v2 **FAIL**, conservato, per il controllo nativo che includeva una finestra di priming silenzioso nel minimo steady. Nessun risultato è stato riscritto.

| Fase NL guest | RMS medio | Esito |
| --- | ---: | --- |
| Baseline N−1 | 0.07056323055 | PASS |
| Gain −12 dB | 0.01773599765 | PASS |
| Mute | 0 | PASS |
| Unmute | 0.07060873830 | PASS |
| Mix completo locale | 0.09970735220 | PASS |
| Mix completo ritorno | 0.09971123665 | PASS |
| Ripristino N−1 | 0.07060944640 | PASS |
| Differenza energia N−1 | 2.997287538 dB | PASS |
| Arresto 48 kHz | — | PASS |
| Silenzio dopo arresto | 0 | PASS |
| Riavvio 44.1→48 kHz | 0.07058730670 | PASS |
| Soak limitato 10 s | 0.07058620235 | PASS |
| Arresto 44.1 kHz | — | PASS |

Queste prove dimostrano la catena steady nel guest moderno, con transitori startup riportati, non l'affidabilità del vecchio driver sul PC principale o un soak prolungato. Nessuna operazione nel guest è stata eseguita da questo worker: il coordinatore possiede esecuzione e raccolta.

Il checker nativo ora supporta `--verify-pair --settle-ms 1000`, separando startup e steady come l'osservatore della suite NL. La correzione modifica il confine temporale dichiarato per escludere il priming noto, non le soglie di misura. Startup resta visibile in JSON e qualifica lo stato; i salti tardivi del driver host legacy rimangono errori. Dettagli, hash della nuova build e prova sintetica in `ENDPOINT_PAIR_CHECK_2026-11-17.md`. Il rerun nativo finale guest con questa build è una nuova evidenza, non una correzione retroattiva del FAIL v2.
