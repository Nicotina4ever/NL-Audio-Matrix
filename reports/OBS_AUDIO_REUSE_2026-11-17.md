# OBS audio: riuso pratico per NL Audio Mixer

Data: 2026-11-17. Indagine statica di sorgenti; nessun dispositivo aperto, nessun driver installato, nessuna impostazione Windows/REAPER/Console modificata. Nessun codice copiato da OBS. I riferimenti di riga indicano lo stato letto durante questa indagine e possono spostarsi dopo le correzioni.

## Risultato

NL possiede già i percorsi fondamentali che servono per eliminare OBS dalle sessioni remote: ingresso ASIO con JUCE, cattura WASAPI, loopback del render, cattura per processo, matrice, bus, uscite WASAPI/ASIO e mix-minus. Incorporare OBS-ASIO nel progetto aggiungerebbe dipendenze senza risolvere il blocco più evidente: il grafo attuale richiede un master ASIO anche per un progetto completamente WASAPI.

La scelta pratica è completare e verificare questi percorsi nativi. OBS resta una fonte utile per confrontare riconnessione, notifiche endpoint e selezione della finestra/processo. L'invio del mix come microfono di una normale app richiede comunque un endpoint capture Windows: il solo mixer user-mode non lo crea.

## Evidenze locali osservate

Inventario: è presente `obs-asio/`, commit `a250623e56debca699d5c60e1d6ff676aaa1002e`; non è emersa una copia completa di OBS Studio nella ricerca dei sorgenti locali esaminati.

| Funzione | Evidenza | Implicazione |
| --- | --- | --- |
| Backend OBS-ASIO | `obs-asio/src/asio-input.cpp:48`, `:136`, `:331` | Il plugin usa `juce::AudioIODeviceType::createAudioIODeviceType_ASIO()` e callback JUCE; NL usa già la stessa famiglia di API. |
| Consegna audio OBS-ASIO | `obs-asio/src/asio-input.cpp:179`, `:289` | Conversione dei riferimenti ai canali verso `obs_source_audio` e `obs_source_output_audio`; quest'ultimo è un punto di integrazione OBS, non un endpoint microfono Windows. |
| Dipendenze OBS-ASIO | `obs-asio/CMakeLists.txt:19`, `:20`, `:22`, `:70` | Il plugin così com'è richiede libobs, frontend OBS, Qt Core/Widgets e JUCE. Non è una libreria audio autonoma già pronta da collegare a NL. |
| Layout OBS-ASIO | `obs-asio/src/asio-input.cpp:124` | L'uscita è organizzata secondo layout speaker mono-stereo-surround. Non fornisce automaticamente la matrice universale N×M richiesta da NL. |
| Backend NL | `app/CMakeLists.txt:55`, `:80`, `:82` | Il router collega JUCE audio devices/basics e i moduli WASAPI/process-loopback/driver NL. Non collega OBS né Qt. |
| Cattura per applicazione | `app/src/process_loopback.cpp:164`, `:187`, `:225` | Usa direttamente `AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK`, `ActivateAudioInterfaceAsync` e capture shared/event callback. Non serve OBS per questa capacità. |
| Loopback endpoint | `app/src/wasapi_loopback.cpp:264`, `:274`, `:332` | Usa direttamente `AUDCLNT_STREAMFLAGS_LOOPBACK` e `IAudioCaptureClient`. |
| Routing e mix-minus NL | `app/src/router_main.cpp:1618`, `:1918`, `:2153`; `app/src/mixer_main.cpp:1039` | Esistono snapshot del grafo, esclusioni di sorgenti da bus/destinazioni e serializzazione GUI del mix-minus. |
| Separazione GUI/audio | `app/src/mixer_main.cpp:782`; `app/CMakeLists.txt:172` | La GUI avvia il router separato e non apre dispositivi audio propri. Questa separazione è già adatta a un mixer leggero. |

## Confronto con i sorgenti primari OBS

Consultazione online il 2026-11-17; URL sul ramo mobile `master`, quindi non sono un riferimento immutabile di release.

- Il modulo [win-wasapi/CMakeLists.txt](https://github.com/obsproject/obs-studio/blob/master/plugins/win-wasapi/CMakeLists.txt) collega `OBS::libobs` e Avrt. Si può isolare il problema di cattura Windows, ma il modulo consegnato non è indipendente da OBS.
- [win-wasapi.cpp](https://github.com/obsproject/obs-studio/blob/master/plugins/win-wasapi/win-wasapi.cpp) usa Core Audio e process-loopback, mantiene stato di connessione, selezione finestra/processo, segnali di riavvio e thread di riconnessione. Questi aspetti sono utili come confronto funzionale dei backend NL già presenti; non dimostrano la qualità del runtime NL.
- [libobs/CMakeLists.txt](https://github.com/obsproject/obs-studio/blob/master/libobs/CMakeLists.txt) include audio, video, scene, grafica, encoder e dipendenze FFmpeg nello stesso target condiviso. Collegare libobs senza usare la GUI OBS non produce di per sé una libreria limitata al solo audio; un'estrazione avrebbe lavoro di separazione e manutenzione proprio.

## Buchi concreti e correzioni prioritarie

1. **Protezione uscite ASIO.** Nel codice letto, `router_main.cpp:2468` ritenta l'apertura con tutti gli output se la maschera selettiva fallisce; `:2474` fa lo stesso per input-only. Anche `ExtraAsioDevice`, circa `:1414`, contiene un fallback analogo. La callback principale azzera gli output aperti (`:1682`). L'enumerazione non autorizza l'apertura o l'azzeramento di uscite altrui: eliminare questi fallback automatici o vincolarli a un consenso esplicito già rappresentato nel progetto. Testare il comportamento con un backend fittizio che rifiuti la maschera input-only, senza aprire hardware.
2. **Clock senza ASIO.** `mixer_main.cpp:911` rifiuta il progetto senza driver selezionato; `router_main.cpp:2347` crea sempre il master ASIO e `:3870` avvia il grafo dalla sua callback. Prima soluzione utile: scheduler dedicato per progetti senza sorgenti/destinazioni ASIO, con blocco/rate configurabili e ring esistenti. Il clock non deve essere ottenuto aprendo un'uscita fisica implicita. Per il completamento v2 va disaccoppiato anche il grafo dei progetti ASIO.
3. **Inventario/rescan.** `refreshInventory()` viene invocato nel costruttore (`mixer_main.cpp:2583`) e imposta `inv.loaded` sulla presenza di ASIO (`:2993`). Separare stato "scansione completata" da disponibilità ASIO, offrire rescan e notifiche endpoint senza aprire driver ASIO ripetutamente durante una sessione.
4. **Endpoint generici e recovery multicanale.** Le chiamate `chooseName` usano ancora fallback `CABLE Output` (`router_main.cpp:2782`) e `CABLE Input` (`:3020`, `:3737`). La riconnessione render apre due canali (`:3750`) mentre l'avvio iniziale ne apre fino a 32 (`:3038`). Usare identità selezionate/persistenti, evitare fallback silenziosi su un altro endpoint e conservare la mappa multicanale al recovery.
5. **Guardie canali.** Sono presenti array e clamp a 32 canali in callback/cattura (`router_main.cpp:925`, `:1649`; `wasapi_loopback.cpp:21`). Non sono capacità universali dinamiche: documentare temporaneamente la guardia e poi sostituirla con strutture dimensionate prima dell'avvio del thread audio. OBS non elimina questo lavoro.
6. **Picker applicazioni e test di sessione.** La GUI usa un campo testo processo (`mixer_main.cpp:2022`); il router sa già risolvere nome eseguibile e titolo (`router_main.cpp:541`). Un picker di processi/finestra migliora l'uso reale senza importare il frontend OBS. Restano da misurare su hardware invio, ritorno, mix-minus, recovery e convivenza REAPER/Console.

## Criterio dimostrabile e limiti

Per il percorso senza OBS: segnale di test distinto → matrice → endpoint render scelto esplicitamente → capture corrispondente misurato, con un processo remoto di ritorno escluso dall'invio. Il test deve controllare i campioni/frequenze, la continuità e il mancato rientro del ritorno nel send; i soli meter non bastano.

Questa indagine dimostra la presenza di implementazioni sorgente e i loro punti di ingresso, non un test audio reale né la compatibilità multi-client ASIO. Non prova che un'app remota veda il mix come microfono se manca un endpoint capture virtuale installato. Nessuna build o prova hardware è stata eseguita da questa sottoattività; i risultati della sessione principale vanno consultati in `reports/TEST_STATUS.md`.

Nessun REA Evidence ID: l'oggetto di questa sottoindagine è codice sorgente disponibile; secondo la skill REA non serve aprire una sessione binaria per ordinaria analisi di repository. Tutti i percorsi sopra sono evidenze da lettura statica con strumenti ordinari.

## Verifiche offline successive alle correzioni

Questa sezione registra le prove eseguite dopo l'indagine statica e dopo la build finale Mixer 0.1.1 / Router della sessione principale, inclusa la correzione della guardia periodo ASIO e l'ultimo rebuild mixer per i default di monitoraggio. Questi run sostituiscono quelli precedenti delle 00:38/00:39. I buchi elencati sopra descrivono il codice letto inizialmente; i risultati qui sotto documentano i percorsi corretti effettivamente verificati, senza una prova hardware.

- `tools/Test-MixerConfig.ps1`: **PASS, 11/11 casi**, exit 0. L'export CLI della GUI è stato validato con `NLMatrixRouter --validate`: progetto senza ASIO, clock indipendente persistito anche con inventario ASIO, stereo verso quattro canali con mappa `[0,1,-1,-1]`, mix-minus, gain/pan/polarità/mute/enabled, identità e offset main/extra ASIO, formato automatico 0/0 e manuale 96000/512. Accettata inoltre configurazione ASIO 192000/64: la guardia scheduler indipendente non deve respingerla. Progetto senza sorgenti rifiutato con exit 2. Nessuna sessione GUI o stream audio avviato. Evidenza: `reports/mixer-config/20261117-004323-782/summary.json` e config/log nella stessa directory.
- `tools/Test-IndependentClock.ps1`: **PASS, 14/14 casi**, exit 0. Grafo indipendente 48000 Hz/256, due sorgenti sintetiche a quattro canali, destinazione null e render dal nome UUID inesistente. Due sorgenti: 187392 frame, 732 callback, RMS L -12.05398 dBFS. Con ritorno escluso: 187136 frame, 731 callback, RMS L -15.05513 dBFS, picchi 0.25 su ciascuno dei quattro canali. Differenza RMS 3.00115 dB, attesa 3.0103 dB. Nessun periodo scheduler perso nei due run; salute sempre positiva dopo il warmup, ASIO vuoto, render inesistente rimasto offline. Rifiuti clock/rate/buffer/periodi errati, master ASIO inesistente e sorgente ASIO senza binding: PASS. Evidenza: `reports/independent-clock/20261117-004251-112/summary.json`.
- `NLMatrixRouter --matrix-test --seconds 4`: **PASS**, matrice 4×8 sorgenti verso 4×8 destinazioni, errore massimo 0, underflow 0. Il test indica due secondi deterministici di segnale, pur ricevendo durata richiesta quattro secondi. Log: `reports/independent-clock/20261117-004251-112/matrix-test.log`.
- `NLMatrixRouter --resampler-test`: **PASS** per 96000→48000, 44100→48000, 48000→96000, 48000→48000 Hz; frequenze misurate L 1001 Hz / R 2001 Hz. Log: `reports/independent-clock/20261117-004251-112/resampler-test.log`.

Identità SHA-256 dei binari invariati durante i test:

```text
NL Audio Mixer.exe  FB16F62FA0C3FA3D7A53FBE7E38AF3BCC7120D62A66454D9CC7C067BD35F5679
NLMatrixRouter.exe  B31D8E08487D144ACB5D21CD5410ACC68A51DD7820F30F7DE13975C01E3BBEE4
```

I test verificano il clock e i livelli del grafo interno, la configurazione prodotta dalla GUI e i controlli di errore. Non provano campioni su endpoint fisici/virtuali, convivenza multi-client ASIO con REAPER/Console, latenza hardware o una chiamata remota reale. Non è stato aperto alcun dispositivo fisico: i percorsi audio dei run usano soltanto generatori/null e un nome render inesistente; i progetti ASIO sono stati solo validati.
