# Matrix e Mixer nella VM Windows normale — 17 novembre 2026

**Esito finale v6: PASS,100artefatti raccolti e verificati SHA256.**
`reports/vm-standard-audio/20261117-final-native-v6/collected/evidence/summary.json`.
Tutte le13fasi NL passano (PASS_WITH_STARTUP_TRANSIENTS), incluse SRC44.1->48,
riapertura e soak10s. Su entrambi i grafi48k e44.1k:0periodi persi,0errori
render,0client vuoti,0starvation; queue Windows negoziata50ms. Stima interna
120.33/120.80ms, non latenza misurata rete/end-to-end. MatrixUI12controlli,
MixerUI10, prova clock con stall30ms e client nativo stretto passano.
Il backend finale e' `WasapiRenderOutput`; i FAIL v1/v2/v3/v4 sotto rimangono
storici e non vengono sovrascritti. v5 predisposta ma non eseguita.

**Chrome sul router finale: PASS locale**, con toni1000/2000, capture reale
stereo48k/16bit, echo/noise/AGCfalse,20finestre;0finestre con residui di fase
oltre0.002, picco residuo circa8e-6. Evidenza
`reports/vm-standard/20261117/chrome-final-separated.json`. E' un breve smoke
test, non una chiamata o una certificazione della continuita' per ore.
La precedente prova sullo stesso router con toni1000/1040 resta FAIL
(`chrome-final-native.json`): sideband occasionali contaminavano la misura
del tono adiacente. Il test d'identita' usa ora toni distanti; la verifica dei
residui di fase rimane separata e produce PASS_WITH_BROWSER_TRANSIENTS se trova
finestre anomale, senza nasconderle nel PASS d'identita'. Nessuna soglia e'
stata allargata. Cinque controlli sintetici del nuovo analizzatore passano:
`chrome-analyzer-selftest-final.json`. Il primo FAIL browser non e' cancellato
ne' considerato risolto da una singola successiva prova breve.

L'utente ha autorizzato liberamente le operazioni nella VM VMware esistente,
inclusi driver e prove, chiedendo di proseguire anche la vecchia interfaccia.
Il PC principale rimane fuori da queste installazioni. Snapshot completato:
`NL-pre-signed-cable-20261117`, UID1. Il dialogo Player `Invalid option: --reload`
non ha impedito il funzionamento di VMware Tools; gli script non invocano
quell'opzione. Il lancio asincrono usa `vmrun runProgramInGuest -noWait`.

## Driver e hardware realmente rilevati

- Guest TESTNLMATRIX, Windows11 Pro build26300, VMware Tools e Chrome presenti.
- TESTSIGNING No; BCD invariato prima/dopo le prove.
- VB-CABLE originale **3.3.1.7**, `oem13.inf`, servizio VBAudioVACMME attivo;
  firma Microsoft Windows Hardware Compatibility Publisher valida. SYS SHA256
  `F01344602472F1B527DE5EE98F18987C03DB48FEA444E457D061E937F1D531D5`.
  Il target era gia' presente nella VM: la verifica e' idempotente e non ha
  reinstallato il driver. Nessuna patch al SYS, nessun driver NL di test necessario.
- FocusriteUSB ASIO4.150.0.432 collegata al guest: input1/2,48kHz/256 campioni,
  931callback/238336frame, engineHealthy=true,0outputASIO aperti, exit0.
  Questo prova l'acquisizione, non l'identita' fisica dei canali con segnali distinti.
- Il VB-CABLE1.0.3.5/2014 dell'host rimane invariato; non e' il driver collaudato qui.

Baseline: `reports/vm-standard/20261117/{baseline-state,driver-state,focusrite-input}.json`.

## Risultati misurati e limiti

| Prova | Risultato | Evidenza locale |
| --- | --- | --- |
| NL->render virtuale->driver->capture indipendente | 13fasi PASS_WITH_STARTUP_TRANSIENTS: N-1, gain−12, mute/unmute, ritorno/fullmix, rilascio, riapertura, SRC44.1->48, soak10s | `reports/vm-standard-audio/20261117-modern-cable-parallel-v2/collected/evidence/nl-route/summary.json` |
| Matrix originale, Quick Connect reale senza ASIO | 12controlli PASS; toni1000/1040 stereo attraverso il cavo, preferenze/layout invariati | stessa cartella, `legacy/summary.json` |
| Mixer GUI0.2.0 | 10controlli PASS; profili, binding mancanti, PNG960/1180/1600, nessuna apertura audio | stessa cartella, `mixer-ui/selftest.json` |
| Client interamente nativo,8s1000/1040 | PASS_WITH_STARTUP_TRANSIENTS; `--settle-ms1000`,0residui di fase grandi dopo1s,0capture discontinuities/timestamp errors/starvations | `reports/vm-standard/20261117/native-modern-steady.log` |
| Chrome reale, getUserMedia exact device | PASS; vero CABLE Output, stereo48k/16bit, echo/noise/AGCfalse,20finestre, toni distinti, nessun fake device o output udibile | `reports/vm-standard/20261117/chrome-smoke-hann.json` |
| Config mixer e wizard sugli ultimi binari | 13+13 PASS; engine/matrix JSON e tipi sorgente ignoti rifiutati | `reports/mixer-config/20261117-152804-281/summary.json`, `reports/mixer-remote-setup/20261117-152804-283/summary.json` |

I transitori iniziali restano separati dai risultati steady: i test non
certificano un avvio senza discontinuita'. Il primo secondo e' esplicitamente
misurato e riportato, non cancellato. Il criterio stretto steady continua a
rifiutare salti tardivi; non e' stato sostituito da una semplice misura RMS.

Il browser verifica identita' e segnale dei canali, non la continuita' di fase.
La stima spettrale usa finestra Hann con correzione del guadagno coerente;
conserva anche i valori della misura rettangolare. Il primo risultato browser
FAIL e i precedenti errori CDP/PowerShell5.1 rimangono nelle rispettive cartelle.
RMS misurato circa0.07061, ampiezza circa0.09984, separazione peggiore circa−97dB
nel breve test. Nessun WAV, invio remoto o chiamata WebRTC effettuato.

Le campagne v1 e v2 restano aggregate FAIL: prima incompatibilita' dell'harness
con PowerShell5.1, poi priming incluso nella finestra di continuita' nativa.
I dati originali non vengono riscritti. La campagna v3 passa il client nativo,
la GUI e la Matrix originale, ma rileva8residui grandi per canale nel full-mix
dopo1.34s: resta FAIL. Il clock perdeva ogni deadline tardiva (8periodi in21.7s),
con ring sceso a395frame rispetto a target2880. E' stato corretto il recupero
dei ritardi ordinari: backlog massimo8blocchi, salto/contatore solo dell'eccesso.
Il drift servo mantiene il suo limite300ppm, senza mascherare perdite di frame.
`--clock-recovery-test` sullo scheduler reale, con stall forzato30ms, passa sul
PC: elapsed635.055ms contro634.667 attesi,0periodi saltati. Anche callback9 e
clock indipendente14/14 passano. Campagna successiva: `20261117-final-parallel-v4`.

La v4 conserva FAIL al soak44.1->48 (4residui grandi per canale a2.602s),
con clock ormai regolare:0periodi persi,0starvation del ring. Passano tutte
le fasi precedenti, il client nativo, la prova clock con stall30ms nel guest,
le due GUI e il BCD. La diagnostica separa quindi il problema del clock dal
percorso di render. Ispezione del sorgente JUCE read-only: il renderer shared
richiedeva il periodo minimo al client Windows, non renderTargetMs. Il ring
del grafo non protegge quella coda da un worker tardivo.

Aggiunto `app/src/wasapi_render.h`: client WASAPI shared nativo, formato mix
effettivo, queue Low20/Balanced50/Safe100ms, polling/MMCSS/SRC preallocato,
retry e distruzione COM sul worker proprietario. Telemetria della coda effettiva,
eventi di client vuoto ed errori API; stima latenza include anche questa coda.
Il backend non assume nomi VB e non apre output non selezionati. Il pacchetto
v5 e' stato solo predisposto, senza esecuzione; v6 include anche la stima di
latenza corretta e costituisce la campagna del renderer nativo finale.

La misura Chrome Hann ha anche5prove sintetiche PASS: due toni corretti,
somma indebita, canali scambiati e silenzio rifiutati dove previsto.
Evidenza `reports/vm-standard/20261117/chrome-analyzer-selftest.json`.

## Consegna e riproduzione

`tools/build-parallel-portable.ps1` compila quattro target e produce
`dist/NL-Audio-Matrix-and-Mixer-2026.11.17-portable.zip`, con Matrix e Mixer in
cartelle separate, router/checker affiancati, guida e manifest SHA256.
Nessun SYS/INF/CAT/DLL proprietario viene incluso. I formati dei profili GUI
restano distinti; il mixer rifiuta i profili motore/matrice invece di interpretarli
come sorgenti di test. Il router attuale e' condiviso dalle due interfacce.

`tools/vm/Install-ParallelApps.Guest.ps1` verifica SHA256 dello ZIP e di ogni file,
estrae esclusivamente in `C:\NLMatrixLab\Applications\` e crea due collegamenti
sul desktop del guest. Mantiene la vecchia installazione e le sue preferenze.
Eseguire un solo engine sullo stesso invio per evitare somme involontarie.

Deploy finale PASS: `C:\NLMatrixLab\Applications\20261117-native`,9file
manifest verificati, collegamenti desktop Matrix e Mixer0.2.0, due profili VM
separati Focusrite Input1/Input2 con ritorno diretto, Auto e avvio fermo.
ZIP SHA256 `8F85BC1F585DFB268F5B4317D1CFD5A08F927BE74FFAAA4EEF09D65253B99850`.
Router SHA256 `5467A0B8022169F4828FFB6698AEF80F1FF404B221A188C42DA390853422B008`;
Mixer `1BC0505DA9BA8887408BC37E37A7E7FC043AE5C9C52F4FFF7054E1B702BFE55B`;
MatrixUI `B535DE53AB5F26B7AFC22A8022C83C6BCDE48E0F15B56775B936D670199D1AC6`.
Report `reports/vm-standard/20261117/parallel-apps-final-deployment.json`.
La cartella precedente `20261117-final` e il suo report restano conservati;
i collegamenti desktop puntano entrambi a `20261117-native`.

Una prova aggiuntiva di apertura normale tramite automazione VMware non e'
stata accettata come verifica visiva: processi/sessioni e finestra Win32 non
corrispondevano alla finestra nella cattura console. I tentativi e i FAIL
`gui-ready*.json` restano conservati; non sono inclusi nel PASS audio v6.
Il helper sperimentale non e' parte degli strumenti consegnati. I processi
aperti da quella prova sono stati chiusi; il laboratorio termina senza router
o GUI NL lasciati attivi. Aprire le applicazioni dai collegamenti del desktop;
nel mixer caricare il file Input1 o Input2 da `Profiles VM`, poi Avvia.
La prova visiva normale e una chiamata reale restano da verificare insieme
all'operatore; selftest GUI10 e QuickConnect reale legacy12 restano PASS distinti.

Il collaudo e' ripetibile con `Run-StandardWindowsAudioCheck.ps1`:
Deploy con endpoint espliciti e legacy wrapper/artifact, Run asincrono, Collect
con verifica hash di tutti gli artefatti. Il helper locale NLVM.ps1 contiene
credenziali di laboratorio e resta ignorato da Git.

Restano chiamate reali a SessionLinkPRO/Source-Connect/Cleanfeed, mappa dei
canali fisici con segnali distinti, hotplug e soak per ore. I buffer piccoli
vanno collaudati sull'hardware:48k/256 e' la base provata, periodo5.33ms e non
latenza totale. Il driver NL proprietario firmato per distribuzione e piu'
endpoint provisionabili restano backlog; il percorso quotidiano qui usa un
driver originale firmato e non dipende da OBS.
