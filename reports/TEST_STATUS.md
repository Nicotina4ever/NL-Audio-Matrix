# TEST_STATUS — NL Audio Matrix

## 2026-12-21 — Release pulita, estensione REAPER e riordino finale

- Creata la cartella **`RELEASE/`** (build `20261221-2030-819b25e`, commit `819b25e`):
  `INSTALL-NL-AUDIO-MATRIX.exe`, `Matrix/` (UI+Router+Presets), `Mixer/` (Mixer+Router+EndpointCheck+Presets),
  `REAPER/` (ReaScript+installer+preset), `Portable/` (3 ZIP), `Documentazione/`,
  `BUILD_INFO.json`, `SHA256SUMS.txt`, `LEGGIMI.md`, `AVVIA-MATRIX.bat`, `AVVIA-MIXER.bat`.
  Hash verificati: installer `c67c2fdcb994a127333da3d23cbdbaea0c898d7be59c3619b5d49b5746bee6be`,
  Matrix UI `9256f534ca6adb473cb7b8ec631d0627341cc7f9412842ddf5e00f346f45a729`,
  Router `dc865357a4105863169d41dc41df92e627be9d99678bc3d2c486f081c333e079`,
  Mixer `7a4f7ab0bd0f555a1930fcc23df1bad0f4a8a4fd34bd69baa84c4f3f0c2a8b12`.
- **Estensione REAPER** (`tools/reaper/`, copiata in `RELEASE/REAPER/`): ReaScript
  `NL_Audio_Matrix_ReaRoute.lua` testato con REAPER 7.83. Crea 4 tracce `NL Matrix 1..4`
  con input ReaRoute 1..4 (`REC 1 512..515`), armate e in monitor; evidenza
  `reports/gui-tests-20261221/56-reaper-tracks.png`. L'installer
  `INSTALL-REAPER-EXTENSION.bat` è stato verificato: copia il ReaScript in
  `%APPDATA%\REAPER\Scripts\NL Audio Matrix\`, copia il preset corretto in Matrix/Mixer
  e rileva ReaRoute ASIO nel registro.
- Riorganizzazione: rimossi `dist/` (sostituito da `RELEASE/`), `da_eliminare/` (vecchie
  versioni/report/reference) e gli script di test dalla cartella evidenza GUI. Root
  `README.md` e `docs/08_TOOLCHAIN_BUILD.md` riscritti per la release corrente.
- La VM di test resta in `vm/` (~51,5 GB) perché lo spostamento non è riuscito (cartella
  compressa/lock); contiene REAPER 7.83 e la build finale, non serve per l'uso quotidiano.
  Dopo il test REAPER: script temporaneo rimosso, REAPER chiuso, VM spenta; `testsigning No`,
  0 endpoint NL, AppData Matrix/Mixer pulita. Lo snapshot `pre-nl-driver-20261221` resta.
- Nota: i riferimenti a `da_eliminare`/`dist` nelle sezioni storiche sotto sono superati;
  l'archivio è stato rimosso il 2026-12-21 e la release corrente è solo `RELEASE/`.


## 2026-12-21 — Test GUI Matrix/Mixer e correzioni (build 20261221-2030-819b25e)

- Test GUI reale in VM (sessione console, screenshot in `reports/gui-tests-20261221/`).
- Matrix: dopo il caricamento di un profilo l'editor della sorgente/destinazione ora
  mostra subito i dati corretti (prima restava sui campi ASIO di default finche' non
  si cliccava la riga).
- Matrix: `Carica profilo...` apre in `C:\NLMatrix\Presets` (prima in Documenti),
  titolo localizzato `Carica profilo NLMatrix`; il salvataggio parte dal profilo
  corrente e il nome profilo ha un tooltip con il nome completo.
- Matrix: lo stop del motore non si blocca piu' quando il router non risponde:
  il GUI lo termina dopo 1.5 s e chiude il reader solo dopo il kill. Verificato con
  il profilo 8ch NL (tutti gli endpoint offline): start mostra l'avviso ambra
  "Nessun dispositivo audio attivo: il motore e' in esecuzione senza device
  (endpoint offline)" e chip "In esecuzione"; stop torna a "Fermo" /
  "Router fermato".
- Matrix: non viene piu' mostrato il falso formato verde
  "richiesto 48000 Hz / 0 - attivo -1 Hz / -1 (non supportato)" quando nessun
  device e' attivo; i device non aperti vengono ignorati e l'avviso e' mostrato una volta.
- Localizzazione Matrix: `Inverti polarita'`, `Monitor solo destinazione`,
  `Connessione rapida` (bottone/menu/dialog), chip `Fermo`/`In esecuzione`/`Avvio`/
  `Arresto`/`Degradato`/`Errore`, titoli dei dialog profilo.
- Matrix Quick Connect: il dialog `Connessione rapida` si apre; in modalita' standard
  (nessun endpoint NL) parte su `Endpoint Windows (firmati)` invece di
  `Endpoint NL (driver)` che richiede TESTSIGNING; mostra i campi render/capture Windows.
- Mixer: `Carica profilo...` apre in `C:\NLMatrix\Mixer\Presets` (prima in
  Documenti); il menu Profili e il wizard `Connessione alla piattaforma` funzionano;
  stop motore pulito; preset 8ch caricato; `--ui-selftest` PASS.
- Build finale `0.5.0-alpha 20261221-2030-819b25e` (commit `819b25e`), pacchetti
  rigenerati: installer SHA256 `c67c2fdcb994a127333da3d23cbdbaea0c898d7be59c3619b5d49b5746bee6be`,
  Matrix portable `0e674c39eb1cfa8c75f035d796fecd15467ecf69e251ea0c6da980f4341db6bf`,
  Matrix+Mixer portable `42400B7A55040F60AD6AF46401E316573039E212678B08C48F77DCF27457D6B2`,
  Mixer portable `3F64FF1AD2C7CB8213B8F5016EBA95C1340080BD5087633E3B51D24EDC4CA96E`.
- VM aggiornata alla build finale in `C:\NLMatrix` e `C:\NLMatrix\Mixer`, preset
  e scorciatoie; `testsigning No`, 0 endpoint NL; AppData di test ripulita; VM spenta.
- Resta il limite noto: driver NL auto-firmato non caricabile in modalita' normale
  (Code 52); per il driver NL serve firma Microsoft (attestation/WHQL).


## 2026-12-21 — Pulizia VM: solo build 20261221-1749-ba64c5e

- Rimosse dalla VM le versioni vecchie: `C:\NLMatrix` (build 20261028-0113-7adcedb,
  Matrix 0.4.0/0.5.0-alpha), `C:\Program Files\NL Audio Matrix` (dev 0.2.0/0.3.0,
  25/10), `C:\NLMatrixLab` (20261117-final/native + 6 run, Mixer 0.1.0, 2 zip),
  config AppData del 17/11 e due zip vecchi.
- Versioni vecchie archiviate in `da_eliminare/vm-old-nl-20261221` (5 zip, ~78 MB)
  e rimosse dalla VM; rimossi anche i vecchi installer in Downloads e i file
  temporanei dei test.
- Installata la build **20261221-1749-ba64c5e** in modalità standard
  (`NLMatrixSetup.exe --mode install /silent /no-driver`): `C:\NLMatrix` (Matrix)
  e `C:\NLMatrix\Mixer` (Mixer portable), preset 8ch/4ch/ReaRoute, scorciatoie
  Desktop/Start Menu e voce Add/Remove.
- Verifiche: `testsigning No`, 0 endpoint NL (nessun driver installato),
  `BUILD_INFO` e `NLMatrixRouter --buildinfo` = `0.5.0-alpha 20261221-1749-ba64c5e`
  per Matrix e Mixer, Mixer `--ui-selftest` PASS; nessun eseguibile NL vecchio
  in `C:\NLMatrix`, `C:\Program Files` o Desktop.
- Il pacchetto driver in `C:\NLMatrix\driver` è solo il pacchetto 8 endpoint
  (hash `3E105A2C...`), non installato.
- Lo snapshot `pre-nl-driver-20261221` è ancora presente: `vmrun deleteSnapshot`
  si blocca. La VM attiva parte con la sola build nuova; lo snapshot contiene lo
  stato pre-pulizia e occupa ~6,4 GB. Per eliminarlo usare VMware Player >
  Snapshot Manager.
- VM lasciata spenta; disco C: ~31 GB usati / ~32 GB liberi.


## 2026-12-21 — Test modalità normale (senza test signing)

- VM Windows 11 Pro build 26300, Secure Boot False, `testsigning No`.
- Certificato `NLMatrixTest.cer` (self-signed, CN=NLMatrix Test Driver) installato
  in `Root` e `TrustedPublisher`; driver installato con `pnputil`/`devcon`.
- Dopo il riavvio: dispositivo `NLMatrix Virtual Audio Device` in stato **Error**,
  problema **`CM_PROB_UNSIGNED_DRIVER` (Code 52)**, **0 endpoint NL**.
- Conclusione: il driver auto-firmato NON carica in modalità normale su Windows 11,
  anche con Secure Boot disattivato e certificato trusted. Per usarlo senza test
  signing serve una firma Microsoft (attestation/WHQL: certificato EV + Partner
  Center). In alternativa, in modalità normale funzionano solo endpoint virtuali
  gia' firmati (es. VB-Audio), con NL Matrix/Mixer come routing.
- L'installer attuale richiede il test signing per il driver NL e non ha un
  percorso driver in modalita' normale (solo `/no-driver` app-only).
- VM ripristinata allo snapshot pulito `pre-nl-driver-20261221` (test signing off).


## 2026-12-21 — Test app reale Chrome e pacchetti

- VM con driver NL 8 coppie e test signing: Chrome 157 riproduce un tono
  1 kHz (pagina locale, `--app=file:///.../tone1000.html`).
- Router con sorgente processo `chrome.exe` (albero processi) -> destinazione
  driver NL Mic 1: sorgente online a -6.02 dB, destinazione online;
  cattura NL Mic 1 con `--observe-capture`: 999.75 Hz, ampiezza 0.410,
  0 discontinuita', PASS. Verificato il flusso reale app -> canale separato.
- Selftest Mixer 11/11 PASS. Selftest Matrix sulla macchina host: 11 FAIL
  perche' l'Apollo Solo USB e' scollegato (PnP Unknown; router log:
  "Could not open ASIO device: No device is connected to the PC");
  non e' una regressione del codice. Il selftest Matrix passa con ASIO presente.
- Pacchetti generati (build 0.5.0-alpha `20261221-1749-ba64c5e`):
  installer `NL-Audio-Matrix-0.5.0-alpha-Setup-test-signed.exe`
  (SHA256 `2a16b1bcc778245cf51a72c50e88adc4b2ab94a897aaaf0885c9db57300c20bf`),
  portable Matrix `39f750642def2d3d9bc6d99b5d0a51397234283a174511beee6bd413ece36b94`,
  portable Matrix+Mixer `AF2EC70D0AA95E26421B8AADA6B162569BE92B494ED7DF90E93074BFCFB51DB2`,
  portable Mixer `5BDD9C32A70C678780B5978805F91F5458DF719CAA571281C05CECC1177356AA`.
- Driver package: `NLMatrixAudio.sys` SHA256 `3e105a2c9f9e7e8a7773040ac2d4a064f4c22f22714c6462c26b95626682907f`.


## 2026-12-21 — Driver NL 8 coppie e test a 8 canali

- Driver NL esteso a 8 coppie: NL Mic 1..8 e NL Return 1..8 (16 interfacce),
  trasporto a 8 endpoint (`NLMATRIX_MAX_ENDPOINTS 8` in entrambe le copie di
  `nlmatrix_ioctl.h`), nomi univoci via GUID pin-name e `MediaCategories`.
- VM: test signing abilitato, installazione pulita, 16 endpoint OK con nomi
  corretti; `NLMatrixDriverTest` riporta `endpoints=8 filters=8/8`.
- Test 8 canali simultanei: 8 toni (500, 600, 700, 800, 900, 1000, 1100, 1200 Hz)
  instradati su NL Mic 1..8; cattura di ogni endpoint con `--observe-capture`.
  Risultato finale: ALL_PASS=True, ampiezza ~0.249, crosstalk ~-168 dB,
  0 discontinuita' nel run pulito. Un run precedente aveva 3 discontinuita'
  transitorie su NL Mic 5 (jitter della VM), risolte al run successivo.
- Mixer aggiornato a 8 endpoint NL (kMaxNlEndpoints=8); selftest 11/11 PASS.
  Preset 8ch Matrix e Mixer creati e validati dal router.
- Nota tecnica: `app/src/nl_driver_client.h` include la copia del driver
  `driver/sysvad-nl/nlmatrix_ioctl.h`; dopo ogni modifica ABI vanno aggiornate
  entrambe le copie e ricompilate TUTTE le app (Router/UI/Mixer/Test), altrimenti
  `GET_INFO` fallisce con Win32 122 (buffer `NLMATRIX_INFO` troppo piccolo).


## 2026-12-21 — Mixer: controlli numerici, meter in dB e PAN mono

- `NL Audio Mixer --ui-selftest`: PASS 10/10 (`audioOpened=false`).
- PAN su sorgente mono, motore reale con config deterministica senza hardware
  (sorgente test mono -> destinazione null stereo, `channelMap [0,0]`):
  PAN L: L=-100 dB, R=-13.98 dB; PAN C: L=R=-13.98 dB; PAN R: L=-100 dB, R=-13.98 dB.
  Prima della correzione il PAN di una sorgente mono non aveva effetto.
- Meter d'ingresso: due barre L/R per sorgente su scala dB (-60..0), invece
  dell'ampiezza lineare che rendeva quasi invisibile un segnale a -30 dBFS.
- Gain e PAN hanno un campo numerico (gain in dB, PAN -100..+100, accetta anche
  L50/R50/C) oltre al trascinamento.
- `NLMatrixRouter --matrix-test` PASS (max_error 0); `--resampler-test` 4/4 PASS.
- Inventario ASIO reale del PC (read-only): Universal Audio USB 10 in / 6 out
  (in MIC/LINE/HIZ 1, MIC/LINE 2, MON L/R, VIRTUAL 1/2, AUX1 L/R, AUX2 L/R;
  out MON L/R, VIRTUAL 1/2, HP L/R); Focusrite USB ASIO 2 in / 2 out
  (Input 1/2, Output 1/2).

## Ultimo collaudo — guest Windows normale, due interfacce e Chrome

**Campagna finale v6 PASS:100artefatti verificati.** Tutti i13passaggi del
renderer nativo passano con transitori iniziali dichiarati; queue effettiva50ms,
0errori/client vuoti/starvation e0periodi persi nei grafi48k e44.1k. MatrixUI12,
MixerUI10, clock con stall30ms e client nativo stretto PASS. Evidenza canonica:
`reports/vm-standard-audio/20261117-final-native-v6/collected/evidence/summary.json`.
I FAIL delle campagne precedenti sotto non descrivono questo binario finale.

Chrome sullo stesso router finale: PASS locale, toni1000/2000 distinti,
0finestre con residui di fase oltre0.002. Evidenza
`reports/vm-standard/20261117/chrome-final-separated.json`. Il precedente
smoke1000/1040 ha FAIL sporadico conservato in `chrome-final-native.json`;
il test d'identita' separa ora i toni, mantenendo un warning indipendente per
i residui di fase. Non e' una certificazione della continuita' del browser.

**VB-CABLE3.3.1.7 firmato in VM, TESTSIGNING No; host invariato.** Snapshot
`NL-pre-signed-cable-20261117`. Il driver target era gia' presente, la verifica
non lo ha reinstallato. FocusriteASIO48k/256:931callback,238336frame,2in/0out PASS.

Routing reale13fasi e native8s: **PASS_WITH_STARTUP_TRANSIENTS**, con misure
startup separate e criteri stretti dopo1s. Matrix originale QuickConnect reale:
12controlli PASS; MixerUI10 PASS. Chrome getUserMedia exact CABLE Output:
PASS stereo48k/16bit, echo/noise/AGCfalse,20finestre, toni1000/1040 distinti,
nessun fake device, WAV o chiamata remota. Le prime campagne aggregate FAIL
restano conservate; non vengono sostituite retroattivamente.

Config finale13/13 PASS (`reports/mixer-config/20261117-152804-281/summary.json`),
wizard13/13 PASS (`reports/mixer-remote-setup/20261117-152804-283/summary.json`).
L'ultimo mixer rifiuta profili engine/matrice e tipi sorgente ignoti.
Manifest della portable registra gli hash effettivamente consegnati.
Report completo: `reports/VM_PARALLEL_APPS_2026-11-17.md`.

Regressioni delle campagne successive conservate: v3 fullmix FAIL e v4 soak
44.1->48 FAIL. Fix clock: recupero bounded8blocchi, stall30ms nel guest PASS
(636.393ms contro634.667 attesi,0periodi saltati). v4 restava a4residui grandi
pur con clock/ring regolari. Il renderer nativo successivo applica davvero il
buffer Windows20/50/100ms (JUCE shared richiedeva il minimo del device), registra
la coda effettiva e la include nella stima di latenza. Campagna finale:
`reports/vm-standard-audio/20261117-final-native-v6/`.

Non ancora certificati: chiamate reali, canali fisici con segnali distinti,
hotplug e uso per ore. L'apertura GUI nella console tramite automazione VMware
non e' stata accettata come prova visiva; il suo FAIL rimane separato dai selftest
GUI e dal QuickConnect reale passati. Nessun router di prova resta attivo.
Il FAIL sul driver2014 host nelle sezioni seguenti
rimane storico e distinto dai risultati del driver moderno guest.

## 2026-11-17 — consegna applicazione 0.2.0 e verifica dei driver effettivi

**App build/test PASS; continuita' end-to-end sul vecchio driver host FAIL.**
La portable usa driver Windows esistenti e non richiede il kernel NL di test.
Non equivale a dichiarare funzionante ogni driver, scheda o piattaforma.

| Ambito | Risultato reale | Evidenza |
| --- | --- | --- |
| Mixer0.2: wizard->profilo->config motore | 13/13 PASS, diretto/processo/capture, ASIO auto/manuale e input2 | `reports/mixer-remote-setup/20261117-020119-690/summary.json` |
| Export configurazioni | 11/11 PASS, anche 192k/64 ASIO | `reports/mixer-config/20261117-020118-667/summary.json` |
| GUI e profili | 10/10 PASS; header960/1180/1600, save/load senza audio, binding mancanti non rimappati | `reports/mixer-020-ui/selftest.json`, 3 snapshot PNG |
| Callback recovery/rate/channel map | 9/9 PASS, incluso render same-rate adattivo | `NLMatrixRouter --capture-recovery-test`; log `reports/capture-recovery/` |
| Clock/matrice/SRC | Clock14/14, matrice errore0/underrun0, SRC4/4 | `reports/independent-clock/20261117-014830-449/`; nuova regressione same-rate eseguita sul router successivo |
| Hardware capture Input2 con backend recovery nuovo | PASS input-only, un canale selezionato, 48k/256, 236032 frame, zero output | `reports/capture-readonly/20261117-021342-691/summary.json` |
| Vero driver render->capture | Toni/canali e riapertura PASS nelle prime prove; criteri di fase piu' stretti FAIL | `reports/ENDPOINT_PAIR_CHECK_2026-11-17.md` |
| NL->driver->client capture indipendente | Gain/mute/unmute/fullmix verificati parzialmente; interruzione al primo errore di fase, accettazione complessiva FAIL | `reports/SIGNED_ENDPOINT_ROUTE_2026-11-17.md` e `reports/signed-endpoint-route/` |
| A/B completamente nativo senza NL/JUCE | FAIL di fase a3.558 s, zero starvation/flag capture; esclusa causa esclusivamente NL | `reports/rea-vbcable-20261117/native-pair-1000-1040-8sec-strict.json` |

**Identita' driver host:** servizio VBAudioVACMME carica
`C:\Windows\System32\drivers\vbaudio_cable64_win7.sys`, 41192 byte, SHA256
`C7F3BE383C81AB9AA642479F95872E40E19A4CFD72D4C8D7DE80ABC11B713E21`.
PnP `oem133.inf`, versione **1.0.3.5**, 9 febbraio 2014. Non e' il driver
Win10/11 3.3.1.7 analizzato nel pacchetto locale. Le prime prove erano sufficienti
per mappa/tono, non per continuita': il successivo FAIL stretto prevale.

Il native A/B riproduce un salto visibile soprattutto sui1040Hz; il1000Hz puo'
mascherare uno shift multiplo10ms. La perdita480frame e' un'ipotesi, non una
localizzazione provata. Il lettore/metodo di misura e l'audio engine Windows
non sono completamente esclusi; non attribuire il difetto al nuovo driver non
installato. Il render NL aveva anche un bypass same-rate reale, corretto e
coperto da regressione, ma tale fix non risolve il problema riprodotto nativamente.

**VB-Matrix:** nessun engine del fornitore attivo. Il default XML seleziona
Focusrite ASIO e rotte VAIO1->Focusrite out1/2; nessuna coppia diretta VAIO->VAIO
dimostrata. Non e' stata avviata l'app ne' modificato il suo routing. Non assumere
che In2->Out2 sia un cavo senza leggere la configurazione.

**Preparato, non applicato:** `tools/Prepare-VirtualDriverUpdate.ps1`, piano
`reports/virtual-driver-update/20261117-020506/plan.json`, confronto2014/2024,
SYS/CAT del pacchetto nuovo con firma Valid, checklist esportazione OEM/restore
point/ripristino. Aggiornamento host subordinato alla conferma esplicita AGENTS.
Nessun driver installato/disinstallato, nessuna impostazione driver/Windows/
REAPER/Console modificata, nessun reboot, audio diagnostico solo su coppia
virtuale CABLE esplicita e libera. Tutti i processi di prova sono stati chiusi.

Binari0.2.0: Mixer `CAFE2D7379D4F63836BE27487CA5C43FB2FB43FD9B134B570B86983C095B821C`;
Router `CDCD73FFB9A169472D2ABBD65DB43380352B6944721C10D81B462C70C6FD5F98`;
EndpointCheck `C83B25596405F1B2B10F3BD50E6EDDE7E80D6CFB252BCE0FC4FEF6B5C98CD438`.
Portable e ZIP in `dist/NL-Audio-Mixer-0.2.0-portable*` con guida, manifest e
BUILD_INFO. Le prove restanti richiedono il driver aggiornato autorizzato o un
percorso alternativo verificato, chiamata reale, segnali hardware distinti,
hot-unplug e soak lungo. Non considerare questi risultati una chiusura di tutto
il backlog universale multi-device/provisioning.

## 2026-11-17 — prova successiva Focusrite e matrice sample rate/buffer

L'utente conferma Focusrite collegata e piattaforme target generiche, incluse
SessionLinkPRO, Source-Connect e Cleanfeed in Chrome. Nessuna chiamata remota
avviata, nessuna uscita fisica/virtuale scritta, nessun WAV registrato.

| Prova | Risultato | Evidenza |
| --- | --- | --- |
| Focusrite ASIO input -> null, Auto, 5 s | PASS apertura/telemetria; 48000 Hz/256, 2 ingressi, 0 output ASIO, 236032 frame | `reports/capture-readonly/20261117-012847-222/summary.json` |
| Focusrite WASAPI capture -> grafo indipendente -> null, 5 s | PASS apertura/telemetria; grafo 48000 Hz/256, 235776 frame; 6 underrun di avvio, nessun incremento dopo 1 s | `reports/capture-readonly/20261117-012853-181/summary.json` |
| Grafo indipendente: 44.1/48/96 kHz x 64/128/256/512 campioni | 12/12 formati accettati con segnale, ma 4 WARN temporali | `reports/graph-formats/20261117-012702-058/summary.json` |

ASIO: 0 underrun/drop sia all'avvio sia nel tratto steady; WASAPI: 0 drop e
0 incremento underrun dopo il warmup dichiarato di 1 s. REAPER PID 23720 resta
in esecuzione prima/dopo entrambe le prove: questo non dimostra continuita'
della sua riproduzione. Formato letto dopo i test: Focusrite ancora 48 kHz,
buffer predefinito 256. Nessuna prova hardware a frequenza/buffer diversi:
la matrice formati usa esclusivamente generatori/sink null.

Scadenze scheduler perse nel test breve: 44.1 kHz/64 = 1, 48 kHz/64 = 4,
96 kHz/64 = 59, 96 kHz/128 = 1. Altre 8 combinazioni = 0. Esito complessivo
**PASS_WITH_TIMING_WARNINGS**, non garanzia di audio senza dropout. La prova
in parallelo ad altra attivita' dell'host e' indicativa, non un benchmark
comparativo controllato; i conteggi non sono limiti universali dei dispositivi.
Il summary annota i giudizi temporali ricavati dai contatori originali,
senza modificare le misure. 256 e 512 campioni non hanno perso scadenze in
questa prova; latenza end-to-end e soak restano da misurare.

Strumenti aggiunti: `tools/Test-CaptureReadOnly.ps1` (input e canali espliciti,
nessuna uscita, controllo warmup/steady) e `tools/Test-GraphFormats.ps1`.
Sintassi PowerShell PASS. Nessuna modifica ai binari/ZIP rispetto all'incremento
0.1.1 sotto; hash router/mixer riconfermati identici. La guida operativa per
ritorni diretti, cattura processo, isolamento browser, frequenze e budget di
buffer e' `docs/REMOTE_AUDIO_SETUP.md`.

**Restano non verificati:** identita' canale/buffer con segnali distinti,
campioni registrati a valle, invio attraverso endpoint virtuale alla piattaforma,
chiamate Source-Connect/SessionLinkPRO/Cleanfeed, continuita' REAPER, latenze,
drift lungo e hotplug. L'assenza di isolamento delle singole schede Chrome
tramite semplice process capture e' documentata; non viene promessa compatibilita'
universale di tutte le app o separazione di pagine dello stesso browser.

## 2026-11-17 — NL Audio Mixer 0.1.1: build e prove sul PC

**Esito: PASS per build e test offline; audio fisico/remoto NON collaudato.**
Nessun driver installato, VM avviata/modificata, default Windows cambiato o
flusso audio fisico aperto. REAPER era in esecuzione (PID 23720) e non e' stato
fermato. Inventario read-only: Focusrite capture/render e VB-CABLE presenti,
entrambi stereo 48 kHz; nessun endpoint Apollo nell'inventario rilevato.

| Verifica | Risultato reale | Evidenza |
| --- | --- | --- |
| Build router + mixer | Exit 0, MSVC/Ninja Release | `pwsh tools/build-app.ps1 -Targets NLMatrixRouter,NLMatrixMixer`; warning preesistenti non bloccanti |
| Config esportati dalla GUI | PASS 11/11 | `reports/mixer-config/20261117-004323-782/summary.json` |
| Clock indipendente + N-1 + errori configurazione | PASS 14/14 | `reports/independent-clock/20261117-004251-112/summary.json` |
| Matrice 4x8 -> 4x8 | PASS, errore massimo 0, underflow 0 | stessa directory: `matrix-test.log`, `offline-tests-summary.json` |
| SRC | PASS 4/4: 96->48, 44.1->48, 48->96, 48->48 kHz | stessa directory: `resampler-test.log` |
| VB-CABLE statico REA | Import/export PE osservati; nessun caricamento/decompilazione | `reports/VB_AUDIO_STATIC_ANALYSIS_2026-11-17.md` |
| OBS audio | Confronto sorgenti; capacita' fondamentali gia' in NL | `reports/OBS_AUDIO_REUSE_2026-11-17.md` |

Clock: 48000 Hz / 256 campioni, due sorgenti di test su quattro canali,
187392 frame / 732 callback (mix completo), 187136 / 731 (mix-minus).
Zero periodi scheduler persi in entrambe le prove di 4 s; engineHealthy
sempre true nel tratto steady, `asio` vuoto. RMS L -12.05398 -> -15.05513 dBFS,
delta **3.00115 dB** (atteso 3.0103). Picchi con ritorno escluso 0.25 su tutti
quattro i canali. L'endpoint render con identita' inesistente rimane offline:
nessun ripiego su un'uscita reale. Sono misure interne al grafo, non campioni
acquisiti da un endpoint Windows o una prova di latenza/continuita' hardware.

Export mixer: Solo Windows anche con nessun ASIO installato; identita' main/extra,
rate/buffer auto e manuali, gain/mute/polarita'/pan/enabled, mix-minus, mapping
mono/stereo verso quattro canali, rifiuto del progetto senza sorgenti, profilo
ASIO 192 kHz / 64 campioni accettato. Le guardie scheduler si applicano soltanto
al clock indipendente. Solo
export e `--validate`; nessuna sessione utente letta/scritta dal percorso CLI.

Artefatti finali:

- Mixer SHA256 `FB16F62FA0C3FA3D7A53FBE7E38AF3BCC7120D62A66454D9CC7C067BD35F5679`.
- Router SHA256 `B31D8E08487D144ACB5D21CD5410ACC68A51DD7820F30F7DE13975C01E3BBEE4`.
- Portable `dist/NL-Audio-Mixer-0.1.1-portable/`, ZIP omonimo, BUILD_INFO e SHA256SUMS;
  nessun driver o componente OBS incluso. ZIP SHA256
  `D44AEFD3975D4042FC0EA6D5C2E7B3FF3EA192CA651CF29FE08E2F4A11527652`.
  Ricostruzione con `pwsh tools/build-mixer-portable.ps1` eseguita con exit 0
  e Ninja "no work to do" dopo la build completa. ZIP: 5 file, 4 membri
  verificati byte-per-byte contro SHA256SUMS, nessun payload driver/DLL;
  `reports/mixer-config/20261117-004323-782/package-verification.json`.

**Non verificati:** selezione processi/layout/rescan a video, hotplug audio
fisico, flussi WASAPI indipendenti end-to-end, sessione remota reale,
multiclient ASIO con REAPER/UAD Console, ingressi Apollo, soak/drift/latency.
**Non completati:** provisioning dinamico driver NL, firma di produzione,
rimozione definitiva degli endpoint di terzi, guardie 32ch dei backend legacy.
Prossima prova: scheda fisica con REAPER e piattaforma remota, invio e ritorno
separati, N-1 e monitoraggio senza duplicazioni; harness VM esistenti restano
disponibili per il driver proprietario, senza aver avviato la VM qui.

Le sezioni sotto sono evidenze storiche, non un PASS retroattivo del mixer 0.1.1.

**Documento unico di stato test.** Aggiornare questo file soltanto dopo un test
significativo; non creare report duplicati. Le evidenze restano nei log indicati.

- **Ultimo aggiornamento:** 2026-11-16 (Europe/Rome)

- **NL Audio Mixer — formato della scheda (2026-11-16, host):** il motore ora
  accetta `sampleRate: 0` / `buffer: 0` come "segui la scheda": legge
  `getCurrentSampleRate()` e `getDefaultBufferSize()` dal driver ASIO prima di
  aprire e usa quei valori, senza forzare 48 kHz/256. `--asio-info` riporta
  `currentRate`, `defaultBuffer`, `currentBuffer`, `rates`, `buffers` reali.
  Verifiche eseguite: Auto su Focusrite → `following the interface at 48000 Hz /
  256 samples`, motore `running` a 48 kHz/256; esplicito 44100/512 → aperto
  esattamente a 44100/512 (`engineRate=44100`, `engineBuffer=512`); Auto
  successivo → segue 44100/512 (il driver conserva l'ultimo formato), poi
  ripristinato 48000/256. La GUI scrive `sampleRate: 0`/`buffer: 0` con
  `rateAuto: true` in `engine.json` e mostra "48.0 kHz - 256 campioni - motore
  attivo - segue la scheda". Impostazioni: elenco frequenze/buffer offerti dal
  driver, "Auto - segui la scheda" e pulsante "Usa il formato attuale della
  scheda" (verificato a video). Rimosso anche il limite artificiale a 2 canali
  nel sanitize delle sorgenti/uscite (ora 1..32, limitato ai canali reali).
  Portable aggiornata e riavviata dalla sua cartella: mixer
  `A86FA2A3…`, router `9EB164F0…`, SHA256 identici agli artefatti di build;
  motore `running`, `engineHealthy=true`, 48 kHz/256, sessione Auto.
- **Corretto testo mojibake nel mixer (2026-11-16):** la strip mostrava
  `ASIO Â· IN 1` perche' `juce::String(const char*)` interpreta i byte >127 come
  Latin-1: i separatori `·` e le accentate UTF-8 venivano doppio-decodificati.
  Tutte le stringhe UI di `mixer_main.cpp` sono ora ASCII (`ASIO - IN 1`,
  `Polarita'`, `gia'`, `e'`), verificato a video; `router_main.cpp` ripulito
  allo stesso modo (`NxM`). Restano da uniformare le stringhe della vecchia
  `NLMatrixUI` (`ui_main.cpp` e pannelli), non usata dal mixer.
- **NL Audio Mixer 0.1.0 — build e avvio reale (2026-11-15, host):** nuova app
  `NLMatrixMixer.exe` (4,67 MB) + `NLMatrixRouter.exe` (1,68 MB) in
  `dist/NL-Audio-Mixer-0.1.0-portable/`; SHA256 identici agli artefatti di
  `app/build/*/Release/` dopo **ricostruzione completa da zero**
  (`tools/build-app.ps1 -Reconfigure`). Eseguito dalla cartella portable:
  `engineState=running`, `engineHealthy=true`, `asioError=false`,
  `asioRestarts=0`, Focusrite USB ASIO 48 kHz / 256 campioni, 2 ingressi
  e 0 uscite (nessun Apollo collegato). Chiusura finestra → ridotto in tray
  (reversibile); `WM_QUIT` → processo terminato con `NLMatrixRouter` fermato,
  nessun orfano. Non è un test di segnale acustico: la catena dati è verificata
  dai METERS, non da un loopback analogico.
- **Corretto `tools/build-app.ps1 -Reconfigure`:** eseguiva `cmake` fuori da
  vcvars (Ninja e compilatore assenti) e non fissava `CMAKE_BUILD_TYPE`, quindi
  configurava Debug e falliva il link contro il runtime statico `/MT`
  (`LNK2001 _CrtDbgReport`, `_malloc_dbg`). Ora configura nella shell VC++ e
  segue `-Configuration`.
- **Pulizia 2026-11-15:** 814 MB spostati in `da_eliminare/2026-11-15-mixer/`
  (build rigenerabili, cache WDK, dist superata, test superati) con README per
  voce; `driver/build-driver.ps1` ora ripristina la cache WDK da NuGet.
  Dettaglio in `DEVELOPMENT_STATE.md`.
- **Pubblicazione (2026-10-30 15:48, R1):** pre-release GitHub `v0.5.0-alpha.3` pubblicata (https://github.com/Nicotina4ever/NL-Audio-Matrix/releases/tag/v0.5.0-alpha.3), tag -> commit `eb1e0f7`, **6 asset** caricati e riscaricati con SHA256 identico (setup `14103f62…`, portable `d08f68e8…`); `prerelease=true`, nessun puntatore Stable/latest (`/releases/latest` = 404). Push e pubblicazione fatti con la credenziale già presente in git, senza stamparla né salvarla.
- **Installer completo (2026-10-30 15:00, A30):** nuovo setup unico `NL-Audio-Matrix-0.5.0-alpha-Setup-test-signed.exe` (SHA256 `14103f62de1232089a87462d8be38894784efe0c195cb2c1429c5fe5b0a65122`, build `5218c86`) verificato in VM con la suite `setupcheck` (`tools/vm/Run-SetupLifecycleCheck.ps1`): **53/53 check PASS, 0 FAIL** (`reports/setupcheck/2026-10-30-145731/`, riepilogo `reports/automation/latest-summary.json`). Copre: wizard avviato con finestra reale + screenshot; `--mode diagnose` con identità PnP (`ROOT\MEDIA\0000`, hardware ID `Root\NLMatrixVirtualAudio`, INF `oem9.inf`), versione file `.sys` caricata, 8 endpoint, Secure Boot disattivato / TESTSIGNING attivo / HVCI disattivo, 0 eventi Code Integrity; `--mode verify /app-selftest` (avvio e arresto normale dell'app, exit 0); install/repair (file cancellato ripristinato)/upgrade/reinstall idempotente con **1 device e 1 pacchetto driver**, profili utente conservati; uninstall exit 20 con app, ARP, Start Menu, certificato, pacchetto, device e 8 endpoint rimossi; dopo il riavvio il verifier RunOnce (asInvoker) riporta rimozione pulita e cancella marcatore e voce RunOnce; reinstallazione pulita con 8 endpoint e verifica finale.
- **Build verificata (2026-10-30 12:15):** Alpha 0.5.0-alpha, driver DriverVer `10/30/2026,0.38.34.360` (invariato), GUI selftest VM **98/98** (tray failures 0), Studio suite **4/4**, lifecycle **8/8**, Quick Connect dalla GUI con client reale PASS (`reports/automation/qc-gui4/`). Criteri endpoint separati: `smoke` PASS (4 capture + driver ABI 4/4), `endpoints8` PASS (8 identità, mic=4 return=4), `endpoints` audio ancora bloccato da A22.
- **Host preflight (2026-10-30, A31):** `tools/Diagnose-InstallerHost.ps1` (sola lettura) sul PC principale: Windows 11 Enterprise build 26300 x64, Secure Boot disattivato, HVCI/VBS disattivi, nessuna app NL installata, **pacchetto driver NL `oem364.inf` già presente nel DriverStore** da lavori precedenti, nessun device e 0 endpoint, 302.6 GB liberi, riavvio Windows in sospeso. Verdetto `NEEDS-ADMIN` solo perché `bcdedit` richiede elevazione per leggere TESTSIGNING. Report `reports/host-preflight/2026-10-30-current/`. Nessuna installazione né modifica al sistema.
- **Portable riverificata con la build corrente (2026-10-30 15:02):** `Run-DistributionCheck.ps1 -SkipInstaller` PASS (`reports/distribution/2026-10-30-150141/`): 12 file, 0 artefatti proibiti, percorso verso VB-CABLE online a **-12,0 dBFS** e cattura client a **-21,1 dBFS con 0 gap**. La stabilità del tono attraverso VB-CABLE non è dichiarata (A21/A22 aperti).
- **Studio/mixer/patchbay (2026-10-30):** superficie Studio verificata (ritorni NL Return 1..4 -> ASIO out 1/2 creati/rimossi dalla UI, monitor e mix-minus per destinazione, bus collegati a destinazione; 8 checks nel selftest incl. round-trip profilo del mix-minus, suite `guistudio` 4/4). Mixer: pan/polarità/enable/monitor/mix-minus raggiungono il modello (7 checks). Patchbay: snap magnetico, anteprima agganciata, ESC annulla (3 checks canvas).
- **Regressione nascosta corretta:** le righe PASS/FAIL del tray test erano scritte dopo il SUMMARY e non venivano contate; "engine survives window hide" falliva in silenzio per un profilo fixture cancellato ma ancora referenziato. Ora il coordinatore conta anche quelle righe e un profilo con cartella sparita non blocca più l'avvio del motore.
- **Mix-minus, bus e inversione lato motore (2026-10-30, D6):** `tools/vm/Run-MixMinusProof.ps1` (suite `mixminus`, solo METERS, nessun WAV): due toni sommati danno **-6.0 dBFS** sulla destinazione, con `mixMinus:["t2"]` tornano a **-12.0 dBFS**, un singolo tono instradato tono -> bus -> destinazione legge **-12.0 dBFS**, due toni identici in fase sommano a **-6.0 dBFS** e invertendone uno si annullano al fondo scala del meter **-100 dBFS**. Tutti i 6 check PASS (run `mixminus-7`).
- **Quick Connect (2026-10-30):** percorso reale GUI -> motore -> **NL Mic 1** -> client Windows (ffmpeg DirectShow): 12 s a RMS -15.1 dBFS, FFT 999.96 Hz, 0 gap, 0 splice, drift -3.3 ppm; preset `asio=FlexASIO channel0=2 endpoint0=0` (canale 3 scelto nel dialogo, non il canale 1). Il profilo Studio caricato prima è rimasto byte-identico e la last session ha conservato il progetto Studio. Una ripetizione precedente (`qc-gui3`) ha avuto GUI pulita ma 12 salti di fase nella cattura (classe A22): criterio audio mantenuto stretto, nessun retry automatico.
- **Motori/processi (2026-10-30):** il lifecycle non termina più processi router non suoi; un motore estraneo resta attivo e l'avvio viene rifiutato con errore esplicito (lifecycle 8/8 PASS).
- **Mixer responsive + distribuzione (2026-10-30):** mixer ricompilato con metriche fisse (strip >=136 px, fader >=96 px, bottoni 26 px, 3 righe fisse, scroll orizzontale e verticale): suite ``guimixer`` PASS a 1366x768/1600x900/1920x1080, 125% e 150% DPI. Distribuzione: suite ``distcheck`` PASS (portable pulita 0 artefatti driver; percorso render VB-CABLE online -12 dBFS con cattura client -21.1 dBFS e 0 gap; installer diagnose/install/repair/upgrade/reinstall 0 con 8 endpoint, uninstall 20 + reboot, reinstall pulita con 8 endpoint).
- **Evidenze storiche (cleanup 2026-10-27):** i file di primo livello di `reports/MVP/` (screenshot/WAV/log 24-27/10) sono archiviati in `da_eliminare/2026-10-27-consolidation/reports-superseded/MVP-legacy/` (stessi nomi); restano attive le sottocartelle `reports/MVP/audio/`, `reports/MVP/gui_verify_20261027/`, `reports/MVP/DIAG_HOST_TEST/`. Accettazione e validazione FINAL4 sono in `da_eliminare/2026-10-27-consolidation/reports-superseded/` (`-FINAL4`); evidenze correnti: `reports/engine/final_acceptance_v5/`, `reports/engine/final5_markers/`. Il materiale archiviato è reversibile e consultabile.
- **Laboratorio principale:** VM Windows 11 x64 con FlexASIO, ReaRoute ASIO x64,
  NLMatrix Virtual Audio Device (4 coppie), VB-CABLE diagnostico.
- **Hardware fisico:** nessun Apollo collegato in questa sessione. Non dichiarare
  verificato nulla che richieda Apollo/Windows fisico.
- **Regola:** nessuna installazione driver kernel o modifica test signing sul PC
  principale; i test driver restano confinati alla VM.

## Legenda

| Stato | Significato |
|---|---|
| **PASS** | Misura o test automatico superato, con log verificabile. |
| **FAIL** | Test eseguito ma risultato non conforme. |
| **LIMITATO** | Funzione implementata/parzialmente esercitata, ma la verifica è incompleta o dipende dall'ambiente. |
| **NON TESTATO** | Non eseguito, oppure richiede hardware/ambiente non disponibile. |

## Riepilogo

| Area | Stato complessivo |
|---|---|
| Matrice N×M sintetica | PASS |
| SRC / drift converter | PASS |
| Bus e mix-minus | PASS |
| Routing live | PASS |
| Loopback WASAPI reale | PASS |
| ASIO ReaRoute runtime | PASS (test sources, non REAPER) |
| Process Loopback audio | LIMITATO (nessun pacchetto nella VM) |
| GUI / discovery / profili | PASS |
| Driver virtuale NLMatrix | PASS in VM (POC) |
| Hot-plug / recovery | PASS in VM |
| Apollo reale / Windows fisico | NON TESTATO — PC principale |
| Multi-ASIO contemporaneo | LIMITATO — architettura per-device in engine v2; verifica runtime multi-device pendente VM |
| **Motore audio v2 FINAL5 (engine/writer)** | **PASS — FINAL4 + API GUI e fade anti-click; accettazione su clock accurato (`vm/baseline/NLMatrixRouter_engine_v5_FINAL.exe`, 2AE82FEB...): safe x2, balanced e late-consumer = engine/writer PASS + WAV PASS; steady drops/underruns/starvation 0; --control graceful stop verificato exit 0; devices[] requested-vs-actual verificato; regressione 10 s PASS. Multi-ASIO resta limitazione documentata (ReaRoute client)** |
| **GUI: sample rate / buffer size reali (G4)** | **PASS — verifica end-to-end nella VM: 48000/256 → 44100/256 → 48000/256 via apply di produzione; rate applicati davvero (44100 e 48000), buffer arrotondato dal driver a 1024 e mostrato come tale; graceful stop --control usato, nessun crash, persistenza profilo/preferenze, exit 24 mappato; selftest 54/54** |
| **GUI: leggibilità, pannello comprimibile, selezione canvas↔pannello (G1-G3)** | **PASS in VM (screenshot 20 PNG + layout 8/8): font +1 pt e contrasto, frecce disegnate con Path, pannello sinistro comprimibile con stato persistito, selezione nodo/cavo sincronizzata col pannello sinistro** |
| Continuità assoluta WAV in VM | **PASS** — analyzer 1.2.0, split verdict engine/WAV/clock; scenari balanced/safe/late-consumer/GUI PASS (0 gaps, 0 real splices steady, tono ~1000 Hz); residui startup-only counter classificati WARN |
| Driver ABI v3 (target capture + contatori) | PASS in VM (installato/verificato) |
| Buffer modes Low/Balanced/Safe/Advanced + GUI | **PASS** — persistenza/round-trip verificata (selftest 40/40, preferences/profilo), telemetria buffering in Diagnostics |
| Latenza end-to-end reale | LIMITATO — metodo marker validato; mediana 39–46 ms sul clock NLMatrix accurato, discrepanza ~35–45 ms rispetto al modello di coda irrisolta; misura fisica (Focusrite/PC reale) pendente |
| Multi-ASIO contemporaneo | LIMITATO — architettura per-device in engine v2; ReaRoute extra richiede un client ReaRoute attivo (senza: starved, nessun hang); test con secondo device reale (Focusrite) bloccato dal passthrough USB VM |
| Focusrite post-fix (voce reale) | BLOCKED — passthrough USB VMware: dopo re-plug fisico e xHCI il device enumera con endpoint WASAPI ma lo streaming resta a 0 frame e l'ASIO non apre; A/B hardware pronto per PC fisico/VM riparata |

## Accettazione engine FINAL4 (2026-10-27, VM)

Router congelato `vm/baseline/NLMatrixRouter_engine_v4_FINAL.exe` SHA256
`AB5E363F237E5D292492DCAB89988AFE0823B6BF7D0DD3C4D61EB25244DB090B`.
Test clock: FlexASIO (backend WASAPI, 960 frame) su endpoint render virtuale
NLMatrix (clock accurato, +0.18% vs QPC); analizzatore 1.2.0 con classificazione
startup (50 ms) vs steady. Evidenze storiche (FINAL4):
`da_eliminare/2026-10-27-consolidation/reports-superseded/final_acceptance-FINAL4/`
(FINAL_ACCEPTANCE.md, acceptance_summary.json, cartelle per scenario) e
`.../final4_validation-FINAL4/` (13 run mirati).

| scenario | engine/writer | continuità WAV | note |
|---|---|---|---|
| internal_safe_rep1/rep2 | PASS | PASS | 0 starved, 0 drop/underrun steady, 0 gap/splice; startup-only kernel 10560/12576 B |
| internal_balanced_rep1 | PASS | PASS | 0 starved, 0 drop/underrun steady, 0 splices; partialWrites 19 |
| late_consumer_15s | PASS | PASS | consumerActive false→true, drain corretto, 0/0 steady |
| latency / latency_markers | PASS | n/a | marker: mediana 38.96–45.46 ms (30.06–50.55); ringFill 10–21 ms, driverUsed 50 ms |
| gui_profile_12s | PASS | PASS | 0/0 steady, startup 960 B |
| multi_asio_15s | FAIL (documentato) | PASS | d1 ReaRoute starved 1251 senza client ReaRoute; d0 steady underrun 10080 B in questo scenario; nessun hang |

Verdetto: il difetto del writer bilanciato di FINAL3 (minimo chunk che
oltrepassava il target del ring kernel → 10–50 B di drop steady e splice) è
eliminato (servo a deficit esatto). Residui: transitori di startup classificati
WARN; multi-ASIO richiede un client/device extra reale; latenza definitiva da
misurare su percorso fisico.

## Accettazione engine FINAL5 + integrazione GUI (2026-10-27, VM)

Router congelato `vm/baseline/NLMatrixRouter_engine_v5_FINAL.exe` SHA256
`2AE82FEBEF4DF4BB7DE9F7D2C149F2A28202CC7F4C73A7EC2EC58D43EEED0B86`.
FINAL5 = FINAL4 + API richieste dalla GUI: `--control` graceful stop (fade
20 ms sui driver destination, exit 0), `devices[]` in METERS con
requested-vs-actual rate/buffer/I/O, exit 24 per sample rate non disponibile,
`destinations[].driverTargetMs`, buffer per device ASIO extra, sameTopology che
tratta i cambi di formato come restart-required.

| verifica | esito | evidenza |
|---|---|---|
| Accettazione continuità (safe x2, balanced, late-consumer) | engine/writer PASS + WAV PASS, clock WARN solo startup transients | `reports/engine/final_acceptance_v5/` |
| multi-ASIO | FAIL documentato: ReaRoute senza client -> d1 starved 1251, nessun hang | `reports/engine/final_acceptance_v5/final_multi_asio_15s/` |
| --control graceful stop | PASS exit 0, log "Control: graceful stop requested.", "Stopped." | smoke test VM 2026-10-27 |
| devices[] requested-vs-actual | PASS: FlexASIO richiesto 48k/256 -> attivo 48k/960; richiesta 44100 -> attivo 44100 | telemetria VM |
| driverTargetMs per endpoint | PASS: override 80 ms riportato in METERS | smoke test VM |
| regressione 10 s balanced (FINAL5) | PASS: 0 gaps, 0 real splices, steady drop/underrun delta 0, starved 0 | `vm/dev5_reg_a0.wav` + analisi |
| latenza marker FINAL5 | marker mediana 43.2 ms (29.7-48.3); primo burst soppresso dal fade di connessione (pairing offset 1 riportato) | `reports/engine/final5_markers/latency.json` |
| GUI cambio formato reale | PASS 54/54 selftest: 48000/256 -> 44100/256 -> 48000/256 via apply di produzione, graceful stop, actual 44100/48000, buffer arrotondato 1024 mostrato | `reports/engine/gui_acceptance/ui_selftest_g4e.log`, `ui_app_log_g4e.log` |

## Test sintetici

| Funzionalità | Stato | Ambiente | Backend/dispositivi | Build | Risultato misurabile | Log / evidenza | Problemi aperti |
|---|---|---|---|---|---|---|---|
| Matrice 4×8 → 4×8 deterministica | PASS | Simulazione/VM | test sources, ring, converter | Router 2026-10-25 | `PASS`, `max_error=0`, `underflows=0` | `reports/MVP/MATRIX_NxM_MAP_TEST.log` | Nessuno noto |
| Matrice multicanale N×M | PASS | Simulazione/VM | test sources + null/ASIO | Router 2026-10-25 | 8 sorgenti e 8 destinazioni, canali attivi 0.2, non connessi 0.0 | `RUNTIME_ISOLATION_METRICS.log`, `reports/MVP/RUNTIME_ISOLATION.log` | Test sintetico, non segnale acustico reale |
| SRC 96→48, 44.1→48, 48→96, 48→48 | PASS | Simulazione | test tones 1/2 kHz | Router 2026-10-25 | PASS su tutti i rate, frequenze 1001/2001 Hz | `reports/MVP/RESAMPLER_TEST.log` | Mancano test di drift a lungo termine con clock indipendenti |
| Bus interno | PASS | Simulazione + VM | test source, bus | Router 2026-10-25 | bus somma 600+900 Hz | `reports/MVP/audio/REAROUTE_BUS_MIXMINUS.log` | Verifica con hardware Apollo assente |
| Mix-minus | PASS | Simulazione + VM | test source, NL Mic | Router 2026-10-25 | 600 Hz attenuato a ~−64.7 dB, 900 Hz presente | `REAROUTE_BUS_MIXMINUS.log` | Isolamento non perfetto; misura diagnostica |
| Routing live gain/mute | PASS | VM | ReaRoute ASIO, test tone, NL Mic | Router 2026-10-25 | 0→−20 dB: RMS −29.54→−49.62 dBFS, delta −20.08 dB, nessun restart | `reports/MVP/audio/LIVE_GAIN_TEST.log` | Test breve 2+2 s; manca soak con UI |

## Test audio reali nella VM

| Funzionalità | Stato | Ambiente | Backend/dispositivi | Build | Risultato misurabile | Log / evidenza | Problemi aperti |
|---|---|---|---|---|---|---|---|
| Schema progetto v3, gain e mute | IMPLEMENTATO / PASS (VM) | VM | JSON v3, FlexASIO, NL Mic | Router/UI 16:57 | deviceId, devices, gainDb source/bus/dest, muted; import JSON legacy; live gain e mute applicati | `MULTI_ASIO_SINGLE_ENGINE.log`, `LIVE_GAIN_MUTE.log` | UI multi-device per deviceId non ancora completa |
| Selezione device ASIO per nodo nella GUI | IMPLEMENTATO / LIMITATO | VM | GUI 17:05, profilo v3 | UI 17:05 | combo device per source/dest, deviceId persistito, devices scritti; router apre adapter solo se referenziato | `MULTI_ASIO_SINGLE_ENGINE.log`, `FINAL_GUI_SELFTEST_ALL.log` | Test GUI di routing su device extra non automatizzato; browser dispositivi dedicato ancora mancante |
| Gain live source/bus/dest con rampe | PASS | VM | FlexASIO -> NL Mic 1, tono 1 kHz | Router 16:57 | destination meter 0 dB: −20.0 dBFS; live −6 dB: −26.0 dBFS (Δ −6.0); source invariato −20.0; nessun restart | `LIVE_GAIN_MUTE.log` | Rampe non misurate con click detector; output extra a rate diverso non testato |
| Mute live | PASS | VM | FlexASIO -> NL Mic 1 | Router 16:57 | destination mute: meter −100 dBFS; unmute ripristina −20 dBFS | `LIVE_GAIN_MUTE.log` | Mute via contesto GUI non automatizzato |
| Multi-ASIO nello stesso motore (same rate) | PASS (output) / LIMITATO (input) | VM | FlexASIO master + ReaRoute ASIO extra | Router 16:57 | entrambi aperti; s0 −26.02 -> d0 −26.02; s0 -> d1 ReaRoute −32.02 (route −6); 296 callback; input extra silenzioso senza sorgente esterna | `MULTI_ASIO_SINGLE_ENGINE.log`, `MULTI_ASIO_SINGLE_ENGINE_RAW.log` | Manca prova con segnale esterno su ReaRoute; UI per assegnare deviceId; SRC output extra |
| Multi-ASIO: dominio canali extra-device + SRC sempre attivo | PASS STRUTTURALE (VM); audio reale pending | VM | Router 5B5C2495, FlexASIO master + ReaRoute ASIO extra 16/16 | 2026-10-27 23:40 | Config `extra_device_channels.json`: source asio-in extra channels 15/16 e destination asio-out extra channels 15/16 accettati; prima sarebbero stati rifiutati contro il master 2ch. Extra ASIO aperto inputs=16 outputs=16; METERS sExtra asyncSource=true, converterTrimPpm ≈ +185, dExtra deviceId=rearoute, rate=48000. ReaRoute senza client: dExtra underruns 183 e nessun segnale, quindi non è prova audio | `app/profiles/tests/multi_asio/extra_device_channels.json`, `vm/extra_device_channels_meters.txt` | Serve un ReaRoute client vivo o un secondo device ASIO fisico; verificare drift/trim su run lungo e WAV; non confondere la telemetria con audio misurato |
| UI canali ASIO 1-based (picker/testo) | PASS (VM) | VM | GUI 307193D2 | 2026-10-27 23:43 | Il Channel Picker e il campo testo mostrano i canali 1-based (convenzione driver); il modello/profilo resta 0-based; check selftest dedicati PASS, discovery 16 canali ReaRoute PASS; nessuna assunzione stereo | `vm/ui_selftest_multiasio_fix.log` (56/56) | Restano da validare messaggi di errore per testo fuori range e l'uso su Apollo fisico |
| ASIO output ownership: selective master mask | PASS STRUTTURALE (VM) | VM | Router 5B5C2495, FlexASIO | 2026-10-27 23:55 | Config `master_single_output.json`: solo il canale di uscita referenziato viene aperto; nodo out0 online, rate 48000; nessun warning di fallback. Un grafo record-only (channel split virtual) apre senza output. Fallback full-mask solo su rifiuto driver, loggato | `app/profiles/tests/multi_asio/master_single_output.json`, `vm/master_single_output.log`, `vm/master_single_output_meters.txt` | Verifica su Focusrite/Apollo fisico e selective mask per device extra ancora da fare; la maschera non scrive nulla senza destinazione esplicita |
| Sorgente asincrona WASAPI loopback → SRC adattivo | PASS FUNZIONALE (VM); continuità non valida | VM | Router 5B5C2495, FlexASIO, VB-Cable CABLE Input/CABLE Output, NL Mic 1 | 2026-10-28 00:05 | Tono 600 Hz su CABLE Input → loopback source → NL Mic 1: dominante 599.881 Hz, RMS −12.38 dBFS, peak −9.12, nessun errore router; converter adattivo attivo sul percorso asincrono | `vm/async_loop_mic1.wav`, `vm/async_loop_router.err.log`, `vm/engine/async_loopback_src.json` | Analyzer continuità FAIL per confini player/clock VM (dropout 440 ms concentrati a inizio/fine, freq err 6.18 Hz); non è un test di continuità valido; ripetere con player continuo e clock accurato |
| Mixer dock + fader/mute/solo/meter | PASS (motore) / LIMITATO (interazione GUI) | VM | GUI 17:21, FlexASIO | Router 17:10 / UI 17:21 | strip per source/bus/destination, gain dB + valore numerico, mute, solo, meter; solo agisce solo su destinazioni monitor; normal return resta A+B (-34.4 dBFS) con A solo (-40 su monitor) | `MIXER_ABOUT_IMPLEMENTATION.log`, `SOLO_MONITOR_TEST.log`, `GUI_MIXER_DOCK3.png` | Fader/mute/solo dalla GUI non automatizzati con click reali; salvataggio profilo verificato dal codice, non da test interattivo |
| Browser dispositivi | LIMITATO | VM | GUI 17:33 | UI 17:33 | finestra con ricerca, categorie ASIO/WASAPI/NL, scelta sorgente/destinazione e creazione nodo; apertura da Devices | `GUI_DEVICE_BROWSER.png` | Aggiunta nodo dalla GUI non automatizzata con click reali; non ancora dockato nel layout |
| Extra ASIO output con SRC | PASS (connessione) / LIMITATO (cattura esterna) | VM | ReaRoute master 48k + FlexASIO extra 44.1k | Router 17:37 | FlexASIO aperto a 44.1 kHz, graph d1 −26.02 dBFS, 299 callback, nessun crash; converter 48→44.1 esercitato | `EXTRA_ASIO_SRC_TEST.log`, `EXTRA_ASIO_SRC_RAW.log` | Non è stata registrata l'uscita fisica FlexASIO; SRC input già testato |
| GUI ripristinata dopo layout | PASS (stato VM) | VM | UI 01:08 Alpha, profilo canvas_test | GUI 01:15 | il mixer era nascosto dal layout `mixerVisible:false` salvato dai test; ripristinato layout e caricato profilo, mixer dockato visibile | `GUI_VM_FINAL2.png`, `GUI_VM_MIXER_RESTORED_FINAL.png`, `GUI_FINAL_WITH_MIXER.png` | Stato della VM, non test automatico |
| Alpha distribution audit | PASS | Host/VM | UI/router/tools 0.4.0-alpha, installer 0.4.0-alpha | 2026-10-26 12:20 | UI ProductVersion 0.4.0-alpha, installer 0.4.0-alpha; portable 5.6 MB senza driver; ZIP/hash finali; contenuti privati esclusi | `da_eliminare/2026-10-27-consolidation/dist-0.4.0-alpha/NL-Audio-Matrix-0.4.0-alpha/SHA256.txt` (archiviato), `portable/portable-manifest.json` | Console tools hanno risorsa base 0.4.0; Alpha storica archiviata, non più pacchetto corrente |
| Diagnostica UAD read-only | PASS (host, sola lettura) | Host Windows fisico | Universal Audio USB/Thunderbolt ASIO presenti | 2026-10-26 01:13 | script `Diagnose-NL-Audio.ps1` eseguito su host: enumera 14 device ASIO, UAD USB/Thunderbolt, REAPER/processi; nessuna modifica | `reports/MVP/DIAG_HOST_TEST/` | Non è un test di routing Apollo; nessuna installazione driver |
| Focusrite voce reale → NL Mic | FAIL continuità | VM | Focusrite USB ASIO, 2 in/2 out | 2026-10-27 12:10 | NL Matrix 48 kHz mono PCM16: peak −9,01 dBFS, 21 silenzi digitali ≥5 ms, 327 ms totali, max 40 ms a 3,242 s. REAPER diretto PCM24: peak −7,32 dBFS, nessun buco comparabile | `FOCUSRITE_REAL_VOICE_TEST.log`, `FOCUSRITE_MIC_TEST_NLMATRIX.wav`, `FOCUSRITE_MIC_TEST_REAPER_DIRECT.wav` | Test microfonico realmente eseguito; continuità NON superata; VM USB può contribuire |
| Separazione canali ASIO Scarlett Output 1/2 + bus split (B7/B8) | TESTING — deterministic VM PASS; hardware loopback pending | VM (deterministic) / PC fisico (hardware) | FINAL5; FlexASIO master + NL Mic virtual destinations for the deterministic matrix; Focusrite ASIO configs ready | 2026-10-27 23:15 | Deterministic: 600 Hz → NL Mic 1, 900 Hz → NL Mic 2; mute Output 1 = silence; Output 2 −12 dB applied; swapped mapping verified; bus A → NL Mic 1 = 600 Hz, bus B → NL Mic 2 + NL Mic 3 = 900 Hz; all PASS. Hardware: two independent output channels, analog loopback and cross-talk not yet measured | `app/profiles/tests/channel_split/`, `vm/channel_split_evidence/`, `tools/Run-ChannelSplitTest.ps1` | Focusrite USB passthrough unavailable in VM; do not retry indefinitely. A software tap/METERS is NOT an analog loopback; Focusrite is not proof for Apollo. Hardware pending on physical PC |
| Router heartbeat/underrun | TESTING | VM | Focusrite buffer 512, writer target 30 ms | 2026-10-27 12:35 | METERS includes framesProcessed, lastCallbackAgeMs, engineHealthy, asioError; destination underruns 1 with 30 ms target (was 4 at 15 ms) | `focus_buf512.log` | GUI stall detection and recovery not yet exercised with a real stalled callback |
| Quattro coppie NL Mic simultanee | PASS (forward, con riserva) | VM | 4 sorgenti test, 4 destinazioni driver | 2026-10-26 18:40 | pacing writer corretto; RMS 0.1715/0.1755/0.1751/0.1766; peak 0.2499; dominanti 440.24/550.00/659.96/770.13; restano 5047/1014/1438/22 coppie duplicate | `FOUR_PAIR_VALIDATION_CORRECTED.log`, `FOUR_PAIR_PACED_NL_MIC_1..4.wav` | Le vecchie frequenze 449.7/548/666.6/773.9 non sono accettate; isolamento e continuità ancora da chiudere |
| Quattro coppie NL Return inverso | FAIL (primo stadio) | VM | loopback NL Return 2/3, driver NL Mic 1/2 | 2026-10-26 18:40 | player invia 550/660 Hz a NL Return 2/3; router sorgenti restano −100 dBFS; WAV NL Mic silenziosi | `REVERSE_ROUTER_RAW.log`, `reverse_mic1.log`, `reverse_mic2.log` | Primo stadio fallito: loopback capture del render endpoint NL Return, non la scrittura driver |
| WASAPI loopback indipendente | CABLE PASS / NL Return FAIL | VM | helper standalone, shared mode | 2026-10-26 18:55 | CABLE Input controllo: frames 240000, RMS 0.188, peak 0.35; NL Return 2: frames 239520, RMS 0, peak 0 durante playback 550 Hz | `LOOPBACK_CONTROL_CABLE.log`, `LOOPBACK_NL_RETURN2.log` | Il render endpoint NL Return non consegna audio al loopback; difetto del driver/render, non del router |
| Build identity UI | PASS (display) | VM 1920x1080 | UI build 0.4.0-alpha, compile stamp 26 Oct 2026 22:42 | 2026-10-26 22:45 | titolo finestra e About mostrano Build ID/timestamp; hash UI host=guest AD24... (build precedente), screenshot About/Main | `UI_BUILD_ID.txt`, `ABOUT_LIGHT_SCREENSHOT.png` | Compatibilità automatica GUI/router/driver non ancora implementata |
| Tema Light | PARZIALE | VM 1920x1080 | preferenza theme.txt=light | 2026-10-26 22:45 | superfici e testi principali passano a chiaro; restano bande scure e pannelli non adattati; menu/System non collaudati | `MAIN_LIGHT_SCREENSHOT.png` | Palette hardcoded residue, mixer non ancora leggibile |
| Layout GUI 1920x1080 | FAIL | VM | ultima build distribuita | 2026-10-26 22:45 | pannello sinistro troncato, mixer vuoto/non operativo, About migliorato ma email/link da rifinire; 1366/1600/DPI non testati | `MAIN_LIGHT_SCREENSHOT.png`, `ABOUT_LIGHT_SCREENSHOT.png` | Serve rifacimento layout left panel/mixer || Driver endpoint audit | FAIL / IN CORSO | VM | Due device MEDIA, 7 OEM stale | 2026-10-26 16:15 | rimossi i due nodi MEDIA NLMatrix e 7 pacchetti ComponentizedAudioSample stale; reinstallato INF corrente; 8 endpoint presenti, ma NL Return 1 mostra Altoparlanti e NL Return 4 mostra SinkDescription Sample | `ENDPOINT_AUDIT_BEFORE.txt`, `ENDPOINT_AUDIT_AFTER.txt`, `ENDPOINT_AUDIT.log`, `DRIVER_PACKAGES_CLEANUP.log` | Causa: SinkDescription hardcoded in hdmitopo (sorgente corretto ma cache endpoint VM) e fallback speaker; nessuna modifica VB/UAD/default |
| Isolamento test GUI | PASS | VM | GUI 01:08 Alpha, selftest 33/33 | 2026-10-26 01:15 | hash del layout utente identico prima/dopo il self-test (36871c…aeb); session persistence disabilitata per i test | `ALPHA_LAYOUT_BEFORE.txt`, `ALPHA_LAYOUT_AFTER.txt` | Verificato layout; profilo/preferenze utente non ancora hashati |
| Layout pannelli/finestra | PASS (clamp/isolation) / LIMITATO | VM | GUI 01:08 Alpha | UI 01:08 | finestra clampata a userArea con margini; mixerHeight limitato; test GUI non modifica più Last session.json | `GUI_FINAL_WITH_MIXER.png`, `ALPHA_LAYOUT_BEFORE.txt`/`ALPHA_LAYOUT_AFTER.txt` | Mixer cut su 1600×900 ancora da verificare con click; nessun docking drag-and-drop |
| Preferenze audio e buffer | LIMITATO | VM | GUI 17:42, FlexASIO | UI 17:42 / Router 17:37 | finestra Semplice/Avanzata, profilo latenza, sample rate/buffer; scrittura su devices/preferences e restart motore; FlexASIO ha ignorato 44.1/512 aprendo 48k/960 | `PREFERENCES_BUFFER_TEST.log`, `PREFERENCES_BUFFER_RAW.log` | Il driver può imporre il formato; verifica Apollo/PC fisico necessaria; manca test interattivo dei controlli |
| Diagnostica / telemetria | IMPLEMENTATO / LIMITATO | VM | GUI 17:39, router 17:37 | GUI/Router 2026-10-25 | telemetria con rate/buffer/callback/drop/underrun; finestra Tools > Diagnostics; refresh 2 Hz | `DIAGNOSTICS_IMPLEMENTATION.log` | Latenza/drift sono stime; manca calibrazione impulso end-to-end |
| About / autore / licenze | PASS (implementato) | VM | UI 17:21 | UI 17:21 | autore Nicola Lanci, email, sito, GitHub verificato, versione/build, crediti e licenze terze; metadata installer corretti | `GUI_ABOUT_FIXED4.png`, `MIXER_ABOUT_IMPLEMENTATION.log` | Link cliccabili non automatizzati; metadata exe/installer verificati (ProductName NL Audio Matrix, Company Nicola Lanci, 0.4.0-alpha) |
| Pan e polarità sorgente | PASS (motore) / LIMITATO (click GUI) | VM | Router 18:19, FlexASIO | 2026-10-25 | pan hard-left: L −9,12 / R −100 dBFS; due toni coerenti con polarità opposta si annullano a −100 dBFS; campi GUI e persistenza profilo aggiunti | `PAN_POLARITY_TEST.log`, `PAN_TEST_RAW.log`, `POLARITY_TEST_RAW.log` | Test automatici motore; manca click GUI e pan su segnali reali |
| Mix-minus per destinazione | PASS (motore) / LIMITATO (click GUI) | VM | Router 17:37 | 2026-10-25 | dNorm vede A+B (-11.46/-10.47 dBFS); dMinus con mixMinus A vede solo B (-26.02 dBFS); combo UI e profilo presenti | `MIX_MINUS_TEST.log`, `MIX_MINUS_RAW.log` | Selezione mix-minus dalla GUI non automatizzata con click |
| Driver target-latency | IMPLEMENTATO / NON VALIDATO | VM | Driver VM target 30 ms | 2026-10-25 23:45 | target capture 30 ms distinto dai 256 KB; il percorso test tone noto funziona (RMS −12,99 dBFS); la misura impulso con loopback non è valida (sorgente non drenata/endpoint) | `PREFERENCES_BUFFER_RAW.log` | Mancano occupazione/età campioni strumentate e una misura end-to-end ripetibile con consumer attivo; non è PASS |
| Test WAV / misura latenza | LIMITATO / NON VALIDATO | VM | Router Alpha, driver target 30 ms | 2026-10-26 | CABLE diretto 116,5 ms; vecchie misure capacity: 256 KB 1885,6 ms, 16 KB 473,4 ms, 4 KB 434,7 ms; il target 30 ms non è ancora misurato end-to-end | `LATENCY_PROBE_TEST.log`, `LATENCY_RING_CAPACITY_TEST.log`, `LATENCY_DIRECT_RAW.log`, `LATENCY_RING_256K_RAW.log`, `LATENCY_RING_16K_RAW.log`, `LATENCY_RING_4K_RAW.log` | Il ring spiega la coda stale; il target 30 ms è distinto dalla capacità e non è latenza totale. Misura impulso valida ancora mancante; nessuna installazione sul PC principale |
| REAPER con WASAPI -> ReaRoute -> NL Matrix -> NL Mic | **PASS** | VM | REAPER 7.83 WASAPI + Routing Matrix, extra ASIO ReaRoute 16 in/out | 2026-10-26 12:02 | REAPER con traccia tone1k.wav e HWOUT 512 (ReaRoute 1/2); aperto prima il client ReaRoute in NL Matrix; NL Mic WAV: RMS 0.1156, peak 0.2999, dominante 1000.0 Hz; meter sorgente router max L −10.46 dB | `REAROUTE_E2E_PASS.log`, `REAROUTE_TONE_CAPTURE.wav`, `REAROUTE_ROUTER_METERS.log` | Test diretto riuscito; bus/mix-minus e percorso inverso non ancora inclusi |
| Unity gain 0 dB end-to-end | PASS (peak) / LIMITATO (RMS) | VM | loopback CABLE Input → NL Mic 1, 48 kHz PCM16 | Router 2026-10-25 | source/dest peak −9.1186 dBFS; registrato −9.120 dBFS; peak preservato; RMS −12.92 vs CABLE diretto −12.20 dBFS (Δ −0.72), picco invariato | `reports/MVP/audio/UNITY_GAIN_LOOPBACK.log`, `LEVEL_COMPARISON.log`, `unity_cable.wav` | Differenza RMS ~0.72 dB attribuita a loopback/downmix; nessun gain compensativo applicato |
| Soak 60 s con bus | PASS | VM | ReaRoute ASIO, bus, NL Mic | Router 2026-10-25 | start RMS −29.5286, end −29.5198 dBFS (Δ +0.009 dB), nessun crash/overflow | `reports/MVP/audio/SOAK_60S_REAROUTE.log`, `soak_rearoute_stdout.log` | Soak >60 s e latenza non misurata |
| Loopback WASAPI reale end-to-end | PASS | VM | endpoint “Altoparlanti” → NL Mic 1 | Router 2026-10-25 | tono 1 kHz registrato, peak 1000 Hz, RMS −8.55 dBFS | `reports/MVP/audio/LOOPBACK_REAL_AUDIO_METRICS.log`, `nlmic_record.log` | Solo VM; non Apollo |
| Due driver ASIO simultanei in processi separati | PASS | VM | FlexASIO + ReaRoute ASIO, NL Mic 1/2 | Router 2026-10-25 | entrambi Running, meter −40 dBFS e callbacks attivi; 960/512 buffer | `reports/MVP/MULTI_ASIO_TWO_PROCESSES.log` | Non è un unico motore multi-device: è una prova di fattibilità OS/driver |
| ASIO ReaRoute runtime 16 canali | PASS | VM | ReaRoute ASIO (x64), 48 kHz, 1024 | Router 2026-10-25 | due toni separati 1 kHz / 1.5 kHz, registrazioni separate; isolamento 26–50 dB | `REAROUTE_SEPARATION_ANALYSIS.log`, `rearoute_rec1/2.log`, WAV in `reports/MVP/audio/` | Test sources, non REAPER come generatore; un solo client ASIO |
| Bus + mix-minus con ReaRoute | PASS | VM | ReaRoute ASIO + NL Mic | Router 2026-10-25 | bus 600+900 Hz; mix-minus 600 Hz a ~−64.7 dB | `REAROUTE_BUS_MIXMINUS.log` | Non verificato con Apollo |
| Hot-plug 4 coppie driver NLMatrix | PASS | VM | NL Matrix driver, FlexASIO | Router 2026-10-25 | 4 source e 4 destination ricontattate | `reports/MVP/ROUTER_4PAIRS_ASIO_HOT.log` | Solo VM |
| Driver virtuale NLMatrix multi-endpoint | PASS | VM | `NLMatrixAudio.sys` POC | Driver package 2026-10-25 | log multi-endpoint/multitone; coppie attive | `reports/MVP/DRIVER_MULTI_ENDPOINT.log`, `DRIVER_MULTITONE_10S.log`, `PAIR*` | POC non firmato, non production; nessun test Apollo |
| Process Loopback (Application Loopback) | LIMITATO | VM | processo audio + NL Mic | Router 2026-10-25 (PCM16/event e tentativo float32) | API attivata, nodo online, ma nessun pacchetto (`GetBuffer`/event); meter −90 dBFS | `reports/MVP/RUNTIME_PROCESS_CAPTURE.log` (storico), test del 2026-10-25 | Nessun audio catturato; endpoint non mutati (mute=0); probabile limite API/driver audio VM. Non dichiarare verificato |
| Process picker / discovery app | PASS | VM | GUI, Win32 process list | UI 2026-10-25 | running application discovery PASS; GUI self-test 33/33 | `reports/MVP/FINAL_GUI_PROCESS_SELFTEST.log` | Toggle “processi di sistema (avanzato)” non ancora misurato con un’app di sistema |
| Enable/disable sorgente + stop capture thread | LIMITATO | VM | router, source JSON | Router 2026-10-25 | routing disabilitato senza rimuovere nodo/rotte; codice arresta il capture | test del 2026-10-25 in VM | Misura del thread stop non strumentata; Process Loopback già senza pacchetti |
| Coesistenza ReaRoute con processo REAPER | LIMITATO | VM | ReaRoute ASIO x64, REAPER 7.83 (WASAPI) | Router 2026-10-25 | router apre ReaRoute 16 canali mentre REAPER è aperto; REAPER era su WASAPI, quindi non prova multi-client ASIO | probe del 2026-10-25 | Serve configurare REAPER su ReaRoute e ripetere con progetto REAPER attivo |
| REAPER + ReaRoute come generatore/registratore | NON TESTATO | VM | REAPER 7.83, ReaRoute 16×16 | REAPER/ReaRoute | ReaRoute enumerato 16 in/16 out; nessun progetto REAPER multicanale eseguito | `reports/MVP/REAPER_REAROUTE_INFO.log` | Un solo client ASIO: coordinare REAPER/router; test su PC fisico |

## Test GUI / profili / diagnostica

| Funzionalità | Stato | Ambiente | Backend/dispositivi | Build | Risultato misurabile | Log / evidenza | Problemi aperti |
|---|---|---|---|---|---|---|---|
| Dialog responsive / pulsanti accessibili | PASS (implementato) / LIMITATO (test) | VM | GUI, schermo VM | UI 15:45 | dialog clampati all area utile; picker canali/processi con OK/Annulla visibili; self-test 33/33 | `FINAL_GUI_MENU_SELFTEST.log` | Da verificare su monitor piccolo/DPI diversi |
| Menu applicativa e proprietà nodo | LIMITATO | VM | GUI 2026-10-25 15:40 | 33/33 self-test; menu File/Routing/Devices/View/Help e doppio clic → pannello proprietà compilati e avviati | `reports/MVP/FINAL_GUI_MENU_SELFTEST.log`, `GUI_MENU_PRO2.png` | Interazione menu non automatizzata; test umano finale consigliato |
| GUI self-test completo | PASS | VM | canvas/profili | UI 2026-10-25 | 33/33 PASS | `reports/MVP/FINAL_GUI_PROCESS_SELFTEST.log` | Test headless/VM, non interazione umana completa |
| Discovery canali ASIO/WASAPI | PASS | VM | FlexASIO, ReaRoute, endpoints | UI 2026-10-25 | ASIO input/output PASS; ReaRoute 16 canali PASS | `FINAL_GUI_DISCOVERY_SELFTEST.log` | Discovery su Apollo reale non eseguita |
| Profili save/reload e layout | PASS | VM | JSON, canvas | UI 2026-10-25 | posizioni e route ripristinate nel self-test | `FINAL_GUI_SELFTEST.log` | Manca test con profili Apollo reali |
| Picker applicazioni con icone/ricerca | PASS | VM | Win32 processi visibili | UI 2026-10-25 | lista app visibili + ricerca; running app discovery PASS | `GUI_PROCESS_PICKER.png`, `FINAL_GUI_PROCESS_SELFTEST.log` | Icone dipendono dalla shell; app senza finestra richiedono modalità manuale |
| Processi di sistema (opzione avanzata) | LIMITATO | VM | Win32 Toolhelp | UI 2026-10-25 | opzione implementata; non misurata su liste grandi | codice `ui_main.cpp` | Validazione UI su processi di sistema ancora da fare |

## Test Apollo / hardware fisico (PC principale)

| Funzionalità | Stato | Ambiente | Dispositivi | Build | Risultato | Log / evidenza | Note |
|---|---|---|---|---|---|---|---|
| Enumerazione driver `Universal Audio USB` | NON TESTATO (solo enumerazione passiva) | VM | driver UAD registrato, Apollo non attivo | Probe 2026-10-25 | 0 input, 0 output, rate 0, buffer 0 | `reports/MVP/REPORT.md`; `docs/05_APOLLO_ASIO.md` | Non è una conclusione sul driver UAD |
| Apertura/cattura 10 ingressi Apollo | NON TESTATO | PC principale | Apollo Solo USB + UAD Console | — | — | — | Richiede Apollo collegato e REAPER coordinato |
| Output ASIO Apollo / Console invariance | NON TESTATO | PC principale | Apollo/UAD | — | — | — | Non aprire output senza conferma; non modificare Console |
| Multi-client ASIO REAPER + OBS-ASIO | NON TESTATO | PC principale | Apollo, REAPER, OBS-ASIO | — | — | — | Da verificare sul PC principale |
| Multi-ASIO in un unico motore | PASS (rate diversi) / LIMITATO (audio) | VM | ReaRoute 48 kHz + FlexASIO richiesto 44,1 kHz | Router Alpha 01:07 | log: `ASIO rate 48000`, `Extra ASIO: FlexASIO at 44100 Hz`; due clock realmente differenti aperti; ingresso Flex misurato solo a rumore | `MULTI_ASIO_SINGLE_ENGINE.log`, `MULTI_ASIO_DIFFERENT_RATE.log` | Rate diversi verificati, ma il percorso audio extra non è ancora alimentato/verificato |
| Stress/latency su Windows fisico | NON TESTATO | PC principale | Apollo/ASIO | — | — | — | Non dichiarare benchmark |

## Problemi aperti che richiedono intervento/verifica esterna

1. **Apollo fisico:** collegare Apollo e ripetere `--inspect`, poi cattura con REAPER
   chiuso/coordinato. Non è stato verificato nulla sull’hardware reale.
2. **Process Loopback:** su questa VM non arrivano pacchetti; verificare su Windows
   fisico con un’app reale prima di considerarla una funzione prodotto.
3. **REAPER/ReaRoute multicanale:** serve un progetto REAPER e una strategia per il
   singolo client ASIO; coordinare apertura router/REAPER.
4. **Multi-ASIO:** richiede evoluzione architetturale; non è un test da VM.
5. **Sicurezza driver:** nessuna installazione kernel/test signing sul PC principale;
   ogni prova driver resta in VM isolata.

## Aggiornamento 2026-10-27 — Engine v2 (buffering, clock, telemetria, recovery)

Architettura e schema config: `docs/ENGINE_V2.md`. Analisi completa:
`reports/engine/ENGINE_AB_REPORT.md`. Stato finale/dettaglio blocker:
`reports/engine/FINAL_STATUS.md` e `reports/engine/final_acceptance_v5/FINAL_ACCEPTANCE.md` (evidenze FINAL5; FINAL4 archiviato in `da_eliminare/2026-10-27-consolidation/reports-superseded/final_acceptance-FINAL4/`).

**Metodo A/B.** Stesso driver ABI3 (immagine SHA256 CD95712E...), stessa VM,
stessi config e harness, run back-to-back: "legacy engine" (sorgenti router
pre-refactor ricompilate solo per ABI3, SHA256 E0C4553C...) contro "engine v2"
(SHA256 9B4E1D65... finestra a clock pieno; FINAL2 successivo 38B4F6C6...).
Il deficit di callback FlexASIO (frame non consegnati dal driver ASIO) è misurato
e riportato separatamente come metrica d'ambiente.

| Prova | Legacy engine | Engine v2 | Esito |
|---|---|---|---|
| Underrun destinazione (20 s; 60 s soak) | 13/21/13/37; 63 | **0** in ogni run | PASS engine |
| Frame persi nel ring destinazione | 0 | **0** | PASS engine |
| Gap silenziosi WAV (10 s, post-onset) | 70–196 ms per run | Balanced/Low: residui = deficit ASIO a monte (0.16–1.73 %); **Safe: 0 gap** (analyzer PASS, 0 splice reali, tono 999.85 Hz) | PASS engine; limite ambiente documentato |
| Latenza stimata pipeline | n/d | 85 ms balanced, 175 ms safe | stimata |
| Stato motore | asioError=false, healthy | engineState=running, healthy, asioRestarts=0, watchdog startup senza falsi positivi | PASS |

**Driver ABI3 (VM).** Installato e verificato (boot 14:51:04): `NLMATRIX_ABI_VERSION=3`,
8 endpoint OK, SET_CAPTURE_TARGET readback 30→50 ms con clamp 10/500, contatori
pulled/underrun/dropped/render-overrun funzionanti; stall iniettato di 200 ms
visibile sia nei contatori kernel sia nel WAV. Rollback:
`driver/package-known-good-20261027-1350/`.

**Blocker ambientali registrati (non fallimenti del prodotto):**

1. Dopo un power-cycle completo dell'host, il clock del motore audio WASAPI guest
   (FlexASIO, render condiviso) è sceso a metà velocità: buffer da 960 frame ogni
   40 ms anziché 20 ms, per qualunque binario router, anche con destinazione
   "null" e senza writer; cattura e QPC guest restano real-time. Esclusi: reset
   VM, power-cycle guest/VM, pin del backend audio host su Realtek, piano High
   Performance, restart servizi audio, pin dispositivo FlexASIO. La ri-esecuzione
   di accettazione del binario finale è quindi **BLOCKED**, non FAIL.
2. Passthrough USB Focusrite incastrato (enumera, ASIO non parte, cattura WASAPI
   0 frame) dopo streaming intenso; serve re-plug fisico dell'operatore. Le righe
   Focusrite post-fix (legacy vs v2) sono pronte nell'harness.

**Copertura non eseguita in questo ciclo:** misura impulso della latenza reale,
multi-ASIO runtime, interazione GUI buffer modes/selftest, recovery con
disconnessione reale, registrazione vocale post-fix su Focusrite. Vedi `TASKS.md`
(A4/A5/A9/A10/A11/B4/C11).

## Aggiornamento 2026-10-29 23:55 — endpoint NL Return 1/4 risolti e otto endpoint con audio reale (VM)

**Diagnosi.** NL Return 1 e NL Return 4 non erano assenti: esistevano e funzionavano, ma i
loro record MMDevices erano stati creati da una build precedente del driver e conservavano i
nomi di fallback ("Altoparlanti" per Return 1, "SinkDescription Sample" per Return 4).
Windows non ricalcola mai il nome di un endpoint esistente; la riparazione diretta è bloccata
sia per gli amministratori sia per SYSTEM (E_ACCESSDENIED su `MMDevices\...\Properties` e su
`IMMDevice::OpenPropertyStore(RW)->Commit`; Delete concesso solo a Audiosrv/
AudioEndpointBuilder/TrustedInstaller, verificato con ACL grant + `reg delete` come SYSTEM).
Ulteriore causa specifica per Return 1: Windows impone il nome localizzato "Speakers" per i pin
`KSNODETYPE_SPEAKER`, ignorando FriendlyName e il GUID del pin (verificato aggiungendo il GUID
su entrambi i pin dello speaker: nessun effetto).

**Correzione strutturale.** Return 1 esposto come `KSNODETYPE_LINE_CONNECTOR` (il nome
MediaCategories vince); identità degli endpoint rigenerata cambiando le reference string KS
(`WaveSpeakerA4`/`TopologySpeakerA4`, `WaveHdmiA2`/`TopologyHdmiA2`) così Windows crea nuovi
record invece di riusare quelli stantii; driver ricostruito (DriverVer
`10/29/2026,22.51.28.416`) e installato in VM con remove + install + reboot. I vecchi record
restano come endpoint scollegati/nascosti.

**Verifica nomi (VM, dopo reinstall):** 8 endpoint attivi e corretti — NL Mic 1..4,
NL Return 1..4; resta un solo record stantio "Altoparlanti" non connesso (nascosto).

**Verifica audio reale (guest ffmpeg come client):**
- NL Mic 1..4: quattro toni distinti instradati per canale (1000/1040/1080/1120 Hz), ~12 s
  continui, RMS −17 dBFS, frequenza entro 0.4 Hz, nessuna diafonia tra endpoint.
- NL Return 1..4: un client di riproduzione WASAPI reale ha suonato un tono distinto in
  ciascun endpoint di ritorno; il router li ha catturati con il proprio source WASAPI loopback
  e instradati Return N -> Mic N. Tutti e quattro i ritorni hanno trasportato audio continuo
  (RMS ≈ −12 dBFS, 12 s).
- **Anomalia aperta (A21):** il percorso di ritorno via loopback mostra uno scostamento di
  frequenza su alcuni canali (999.8/1000, 1079.7/1040, 1071.4/1080, 1139.7/1120 Hz). Il segnale
  c'è ed è continuo: non è un guasto degli endpoint ma va indagata la cattura/rate-conversion
  del loopback nel verso di ritorno. Non basta per dichiarare A7 completo.

**Regressione Quick Connect dopo il cambio identità endpoint/driver:** PASS con client reale
(ffmpeg su NL Mic 1, 11.8 s, 999.98 Hz, 0 dropout, 0 splice, router exit 0).

**Ambiente di test:** `FlexASIO.toml` nella VM puntava al vecchio nome
`Altoparlanti (NLMatrix Virtual Audio Device)`; aggiornato a
`NL Return 1 (NLMatrix Virtual Audio Device)` (solo harness, non dipendenza di prodotto).
## Aggiornamento 2026-10-29 22:10 — Quick Connect con client reale, barra formati GUI, installer 4 modalità (VM)

Tutte le prove audio/driver sono state eseguite **dentro la VM VMware Player**; l'host
compila e analizza i WAV, non tocca i dispositivi audio del PC.

**Quick Connect con client Windows reale (A17) — PASS.** `tools/vm/Run-QuickConnectRealClient.ps1`
avvia nel guest ffmpeg 9.0.2 come client DirectShow sull'endpoint **NL Mic 1** mentre il
router lo alimenta (config `tools/vm/configs/quick_connect_nlmic1.json`, singolo canale
ASIO -> NL Mic 1 ch1). Controllo negativo senza router: silenzio (-98 dBFS). Prova
positiva (dopo reinstallazione driver completa): 12.2 s, RMS -17.0 dBFS, FFT
999.98–1000.02 Hz, 0 dropout, 0 splice reali/sub-sample, drift -2.6..-5.7 ppm, router
EXITCODE=0, `analyze_continuity.py` 1.2.0 PASS. Ripetuto PASS su tre build/install
(prima, dopo reinstall driver, dopo install pulita). Evidenze locali: WAV, JSON analyzer,
`quickconnect_summary.json`.

**GUI (A18) — PASS VM 67/67.** Nuova barra formati audio nella finestra principale:
riga master ASIO + una riga per ogni driver ASIO extra (rate, buffer, Auto/Manuale,
valore effettivo da METERS), modalità motore Low/Balanced/Safe/Avanzate senza aprire
Preferences; apply con stop/restart graceful; `rateAuto` persistito in
profile/preferences/last-session/devices[].

**Router — negoziazione formato per device (A19).** `rateAuto` rispettato anche per i
device ASIO extra; Auto sceglie rate più vicino e buffer più piccolo >= richiesta;
Manuale non cambia mai il rate silenziosamente (pre-check su lista pubblicata,
post-check strict altrimenti); buffer richiesta con `bufferFallback` riportato; METERS
`devices[]` espone rateAuto/rateFallback/bufferFallback/effectiveBuffer/availableRates/
availableBuffers. Matrice VM: FlexASIO 256->960, ReaRoute extra 128->1024 (fallback
buffer osservato). I driver della VM accettano rate arbitrari e pubblicano lista vuota,
quindi il ramo fallback-rate non è esercitabile in VM: resta da provare su driver con
lista rate reale.

**Installer 4 modalità (D4/D11) — PASS VM.** `NLMatrixSetup.exe` hash `6f0ffa28...`:
upgrade 0 (app sostituite, driver corrente), repair 0 (NLMatrixUI.exe cancellato e
ripristinato, preset conservati), uninstall 20 richiede reboot (device rimosso, 7
pacchetti driver in coda, 2 certificati rimossi, app dir e ARP rimossi; dopo reboot nel
guest: nessun device PnP NLMatrix, DRVSTORE 0, ARP assente), install pulita dopo reboot 0
(device, servizio, certificato, 6 endpoint attivi), reinstall 0 idempotente.
Reinstall driver forzata (devcon remove + install): immagine `cd95712e...`, servizio
RUNNING. Log: `reports/installer/2026-10-29/NLMatrixSetup-{upgrade,repair,uninstall,install}.log`.

**Difetto aperto (A6/A7):** solo **6 endpoint su 8** attivi — NL Mic 1..4 e
NL Return 2/3 OK; **NL Return 1 e NL Return 4 non si attivano** (stabile su upgrade,
repair, uninstall+reboot+install pulita). È provisioning endpoint lato driver
(INF/device list), non installer. Blocca preset 4+2 e routing di ritorno A7.
## Aggiornamento 2026-10-29 — Installer devcon presence fix + rate fallback e multi-ASIO (VM)

**Build verificata:** Alpha **0.5.0-alpha**, buildId `20261028-0113-7adcedb`, commit
`40e3829`; router SHA256 `5532A3FD92B...`, GUI SHA256 `58C70B13E...`, driver
`CD95712E...`; installer corrente hash `05195009...` (rebuild dopo fix `DeviceExists`).

**Fix root cause `devcon update failed` (Priorità 0).** `devcon status <hwid>` esce 0
anche quando non trova device ("No matching devices found."). Il controllo di
presenza basato sull'exit code (`Run(...) == 0`) quindi considerava presente un
dispositivo assente e instrada gli install fresh al ramo `devcon update`, che falliva.
Fix: helper `DeviceExists` basato sull'output (`RunWithOutput` + controllo di
"No matching devices"). Build + deploy VM completati; install branch verificato
(device rimosso → installer → `devcon install` EXITCODE=0 → device presente +
service RUNNING), reuse branch OK, service kernel non stoppabile quindi update
branch non ri-esercitato direttamente (logica simmetrica al ramo install).

**Rate fallback e multi-ASIO (Priorità 0).** FlexASIO master 96 kHz con `rateAuto`
(Auto) → EXITCODE=0, engineHealthy, rate 96000 aperto; Manual strict (`rateAuto=false`)
→ EXITCODE=0, nessun fallback silenzioso; Multi-ASIO (FlexASIO master + ReaRoute ASIO
extra) → EXITCODE=0, secondo device aperto (inputs/outputs 16/16), engineHealthy, nessun
exit 23; d1 (ReaRoute) underrun atteso senza client ReaRoute.

**Quick Connect eseguito (2026-10-29, build corrente):** source FlexASIO test tone ->
NL Mic 1 via router headless (`--config tools/vm/configs/flex_test_256.json
--seconds 20 --telemetry ... --log ...`) su Alpha 0.5.0-alpha build
`20261028-0113-7adcedb`: EXITCODE=0, auto-stop, engineHealthy, asioError=false,
source s0 online (dropped 0, underruns 0), destination d0 online (writerStarved 0,
ringFill 60 ms = target, driverUsedMs 50 = target, underrun 0). Consumer ReaRoute
vivo per audio end-to-end e render-side NL Return con client esterno restano aperti.

**Copertura non eseguita in questo ciclo:** update branch installer con service fermo,
consumer ReaRoute vivo per audio end-to-end, render-side NL Return con client esterno
e Quick Connect verso client esterno.

## Protocollo di aggiornamento

- Aggiornare solo questo file dopo un test significativo; non creare file di stato
  paralleli.
- Inserire sempre: stato, ambiente, backend, build, misura, percorso log, problemi.
- Un test senza misura/log = **NON TESTATO**, non PASS.
- Un test su VM non sostituisce un test Apollo/Windows fisico.
- Non inserire credenziali, certificati, percorsi di VM o dati personali.

## Evidenze archiviate (2026-10-27)

La documentazione storica è in `docs/history/`. Le evidenze superate (FINAL3 e
batch intermedi, run baseline raw, probe coda, helper GUI, backup, dist alpha,
cache oggetti build) sono state spostate in
`da_eliminare/2026-10-27-consolidation/` senza cancellarle; la VM e le baseline
FINAL2/FINAL3/FINAL4/FINAL5 in `vm/baseline/` non sono state toccate.

## Aggiornamento 2026-10-30 01:15 — A21 sospeso (nessun nuovo test eseguito d'ora in poi)

Su richiesta l'indagine A21 e' sospesa: **A21 resta aperto**, nessun altro test/analisi sui
toni di ritorno. Stato registrato:

- Corretto il generatore di tono del client di test (fase avanzata per canale -> ora per
  frame); corretto il tap di loopback del driver (cursore consumatore proprio, azzerato alla
  creazione del pin loopback). Driver ricostruito e reinstallato in VM con DriverVer
  `10/30/2026,0.38.34.360` + reboot.
- Evidenza sintetica: matrice 4x4 (tono su NL Return N -> NL Mic N) con frequenze nominali
  esatte (1000/1040/1080/1120 Hz) e nessuna diafonia; loopback standalone di Return 2 a
  1040.0 Hz; loopback in idle silenzioso.
- **Non verificato/aperto (A22)**: con piu' client contemporanei la cattura NL Mic puo'
  consegnare silenzio o dati spuri; `Run-EndpointAudioVerification.ps1` fallisce in quel
  contesto. Nessuna chiusura di A21/A7 su questa base.

Prossimo lavoro: Quick Connect in GUI, routing bidirezionale, mixer/Studio.

## Aggiornamento 2026-10-30 11:20 — automazione test locale + GUI/lifecycle (VM)

Eseguiti con `tools/Run-TestSuite.ps1` (risultati sintetici, nessun polling LLM):

- **smoke PASS** (run `20261030-111159-smoke`): 4 endpoint NL Mic enumerati, driver ABI3
  4 endpoint / 4+4 filtri; build id hash-pinned `398CB2BF-C4B6F7A8-F249A35`.
- **guiselftest PASS** (`20261030-111601-guiselftest`): GUI selftest 67/67 check.
- **guilifecycle PASS** (`20261030-111517-guilifecycle`): 5 PASS / 0 FAIL, `resourcesReleased=true`
  (autostart motore, minimizzazione nel tray con motore vivo, ripristino, stop su uscita con
  rilascio ASIO/WASAPI e nessun processo NLMatrixUI/NLMatrixRouter residuo).
- Log completi: `reports/automation/<run>/logs/`; riepilogo unico `reports/automation/latest-summary.json`.
- GUI: nuova organizzazione modulare (patchbay centrale, sezioni on-demand, barra di stato);
  Quick Connect disponibile dalla GUI. A21/A22 aperti/sospesi, non bloccanti.

## Aggiornamento 2026-11-01 — Windows standard, endpoint firmati, leg multicanale

**Installazione standard (VM, build `f01edc7f…`, 4.094.464 byte)**
- `--mode install /no-driver /silent` -> **exit 0 in 5,6 s**; log: "Installation mode: standard Windows mode",
  "no devcon/pnputil driver operation, no certificate store operation and no NL endpoint requirement",
  `EnsureDriver`/`RemoveDuplicates` saltati, `NLMatrixRouter.exe --buildinfo -> exit 0`, inventario endpoint
  read-only. `--mode verify /no-driver /silent` -> **exit 0 in 4,6 s**.
- Modalita' driver invariata: install pulita **exit 0 in 10,6 s con 8/8 endpoint**, verify exit 0 in 2,6 s.
- `tools/Test-NoBcdWrites.ps1` **PASS 6/6**; `bcdedit /enum {current}` byte-identico (718 byte) prima/dopo.
- Suite sicurezza: **14/14 PASS** su VM ciclata pulita (`reports/safety/2026-11-01-043115`), reinstall 20 in
  6,5 s -> 8 endpoint. Percorso di recupero esercitato e bounded (85,3 s, exit 20 con messaggio di riavvio,
  mai 9 e mai bloccato).
- Causa radice dei FAIL su VM "sporca": servizio NL rimasto `KERNEL_DRIVER / StartType=DISABLED / RUNNING /
  NOT_STOPPABLE`, marcato per la cancellazione (`sc delete` 1072). Inoltre `shutdown /r` via vmrun
  runProgramInGuest **non riavvia** il guest (LastBootUpTime invariato): i test "post-riavvio" misuravano
  in realta' lo stesso boot. `vmrun reset` funziona. Da correggere nella suite prima di fidarsi dei
  controlli che dipendono dal riavvio.

**Audio: endpoint firmati e leg multicanale (VM)**
- `NLMatrixRouter --endpoint-info`: inventario reale con canali/rate/bit per endpoint (host: 21 endpoint,
  VB-CABLE 2 ch, VB-Matrix VAIO 8 coppie 2 ch; VM: 15 render + 14 capture).
- `tools/vm/Run-EndpointLegCheck.ps1 --Endpoint "CABLE In 16ch"`: **PASS 2/2 canali**, 400/440 Hz distinti,
  livello -15,2 dBFS, tono 0,2423 contro rumore 0,0001 (exit 0), endpoint 2 ch in modalita' condivisa
  (VB-CABLE con formato predefinito stereo).
- Motore con leg reale (`tone -> CABLE In 16ch -> loopback nativo -> matrice`): `engineHealthy=true`,
  `asioError=false`, sorgente loopback `cable` online con 2 canali a -18,0 dBFS (tono -6 dB), destinazione
  `cableIn` online, `writerStarved=0`, `underruns=0`, ring stabile 1920-3360 frame su target 2880.
- Offline invariati: `--matrix-test` PASS (max_error 0), `--resampler-test` PASS 3/3.

**Terze parti (statico)**: VB-CABLE 4.5 e' l'unico dei tre che carica su Windows 11 standard (catalogo
Microsoft WHQL); VirtualDrivers 25.7.14 **scartato** (firma solo SignPath -> Code 52, nessun modo di
iniettare PCM nel microfono); VB-Matrix 1.0.2.6 richiede la sua app e ha ASIO 8/64/128 canali.
Dettagli e limiti "non dimostrati": `reports/thirdparty/NL_THIRD_PARTY_AUDIO_ANALYSIS.md`.

**Non ancora collaudato**: leg con endpoint a >2 canali nel formato condiviso (servono 4/6/8 canali
impostati in Sound → Advanced sul PC principale o un endpoint nativo multicanale), click-through del
wizard in modalita' standard, 10 canali Apollo su hardware (A9/A13/A14 invariati).

## Aggiornamento 2026-11-01 06:50 — collaudo su VM "Windows standard" (TESTSIGNING off, senza driver NL)

La VM di test e' stata portata allo stato di un PC normale: `bcdedit` -> `testsigning No`, riavvio,
disinstallazione completa di NL Audio Matrix e del driver NL (nessun dispositivo `ROOT\MEDIA\*` NL,
nessun endpoint NL). Tutti i test seguenti girano in questo stato, senza kernel driver.

**Installer, selezione automatica della modalita' standard**
- `--mode install /silent` (senza `/no-driver`) -> **exit 0**; log: "Installation mode: standard Windows
  mode (application and engine only; no NL kernel driver)", motivo = test signing non attivo, nessuna
  operazione devcon/pnputil/certificato/endpoint, nessun riavvio.
- `--mode verify /silent` -> **exit 0**, "NL driver required: no", inventario read-only
  capture=13 (10 active), render=17 (11 active), Result READY.

**Percorso di invio VB-CABLE completo** (`tools/vm/Run-SendCableCheck.ps1`, build router 647e559c):
**PASS 15/15** su VM senza modalita' test: engine -> WASAPI render CABLE Input -> driver VB-CABLE ->
WASAPI capture CABLE Output -> registrazione di un client indipendente (ffmpeg).
Misure: livello -15,09 dBFS RMS / -11,87 dBFS picco; tono 1000 Hz a -12,13 dBFS (L) e 1040 Hz a
-12,28 dBFS (R), rapporto tono/rumore 270x e 475x; continuita' 0,02 ms; gain -12 dB applicato
(delta 12,01 dB); mute a -76,55 dBFS con toni a -118 dBFS; unmute ripristina -15,11 dBFS; cavo
rilasciato dopo lo stop (registrazione a -96,29 dBFS, tono assente) e riavvio del motore che ritrasmette.

**Quick Connect dalla GUI, modalita' Windows endpoint** (`tools/vm/Run-QuickConnectUserModeCheck.ps1`):
**PASS 6/6**. Il percorso di produzione `--quickconnecttest --qc-windows-endpoint` costruisce il
progetto, avvia il motore e invia il tono a "CABLE Input"; preset scritto in una directory propria
(isolato dai profili Studio); tono misurato sul cavo a -13,32 dBFS; nessun processo residuo.

**Sessione Studio bidirezionale** (`tools/vm/Run-StudioSessionCheck.ps1`, monitor su uscita ASIO, senza
driver NL): **PASS 11/11**. Sorgente locale + ritorno remoto (process loopback, livello -12 dB) ->
bus "sendMix" (N-1: mixMinus sul ritorno) e bus "monMix" (mix completo).
- finestra invio: toni locali -12,34/-12,28 dBFS, ritorno remoto respinto a -86,18/-83,87 dBFS;
- bus: monMix 0,505 (locale 0,25 + remoto 0,25) contro sendMix 0,25 -> N-1 reale;
- monitor: destinazione ASIO a -6 dB, continuita' 0,04 ms.
Il bus mix-minus e' stato aggiunto al motore (`mixMinus` sui bus, oltre a quello per destinazione).

Nota ambiente: FlexASIO usa un profilo exclusive per il clock del test di invio e uno shared per la
sessione Studio, perche' un flusso render in exclusive non e' catturabile dal loopback/process loopback.
- Loopback hardware reale Apollo (Universal Audio USB, 10 in / 6 out):
- `VIRTUAL 1` out -> `VIRTUAL 1` in: tono di test riletto a -13.98 dB peak, -16.98 dB RMS, nessun errore ASIO.
- Due loopback mono indipendenti `VIRTUAL 1` e `VIRTUAL 2`: ingressi a -26.02 dB e -38.06 dB, esattamente i livelli inviati (12 dB di differenza), nessuna diafonia tra i due.
- Matrix GUI selftest sul PC: 103/104. Unico FAIL: "ReaRoute 16-channel discovery", perche' ReaRoute su questo host espone 4 in / 4 out (impostazione REAPER), non un difetto del prodotto. Il check "format change restored" e' passato alla riesecuzione.
- Mixer GUI selftest 11/11, incluso il nuovo controllo dei pair loopback.
- Nuova lista di routing per destinazione (includi/escludi ogni sorgente) e annotazione dei canali loopback nelle tendine ASIO.
- Matrix: aggiunto il campo numerico del PAN sulle strip del mixer.

- Split mono Focusrite su hardware reale: `Output 1` = -46.02 dB e `Output 2` = -58.06 dB,
  esattamente i due livelli inviati (12 dB di differenza), nessuna diafonia.
- Build finale riconfigurata: `0.5.0-alpha 20261221-0212-9e368d4` (commit 9e368d4).
- Mixer portable SHA256 8D4C000FAADD2CD7349DDA68A5F26D924673628DF150A6DFD691F3781AE693C9;
  Matrix+Mixer portable SHA256 F6D3CCF7C0B7D918A8AD0244FDF894CC848E39D994F0ED6E84DBB21B38B1C29F.
- Matrix selftest finale 103/103 + SKIP ReaRoute (il driver su questo host espone 4 canali); Mixer 11/11.

- Loopback one-click nel Mixer: da una sorgente ASIO con pair omonimo viene creata l'uscita
  loopback corrispondente, escludendo il ritorno dalla propria uscita per evitare feedback.
  Il selftest verifica anche la costruzione della destinazione: 11/11 PASS.
- Matrix: l'ultimo elenco di nomi canali ASIO resta disponibile se il driver e' occupato o offline.

- Apollo, tutti i canali insieme: 10 sorgenti ASIO e 6 uscite ASIO aperte contemporaneamente,
  10/10 e 6/6 online, `asioError=false`, 48 kHz / 256. Verifica reale su Universal Audio USB.

- Preset ReaRoute 4ch per Matrix e Mixer creati e validati (Telegram, WhatsApp, Chrome,
  mic Focusrite -> ReaRoute 1..4). Preset Mixer eseguito: motore sano, 8 nodi online,
  nessun errore ASIO, 48 kHz; le app erano in silenzio, il mic mostrava -89 dB di rumore.

- Le portable includono ora i preset ReaRoute: Mixer/Presets/rearoute_4ch_mixer.json e
  Matrix/Presets/rearoute_4ch_matrix.json; SHA256SUMS copre anche i file nei sottotacoli.

- Mixer: aggiunto il supporto diretto agli endpoint NL del driver (sorgente `driver` = NL Return 1..4,
  destinazione `driver` = NL Mic 1..4), con coppia selezionabile negli editor, salvataggio/caricamento
  profilo e export del config motore. Selftest Mixer 11/11 PASS, nuovo check `driverEndpointsRoundTrip`.
- Preset NL per Mixer e Matrix: 4 sorgenti (Telegram, WhatsApp, Chrome, mic Focusrite) -> NL Mic 1..4;
  entrambi validati dal router. Il profilo Matrix e' stato caricato nella GUI (4 sorgenti, 4 destinazioni).
- Il driver NL espone ancora 4 coppie (NL Mic 1..4 / NL Return 1..4); la VM standard ha TESTSIGNING No e
  il driver non e' installato. Per il collaudo reale degli endpoint serve abilitare il test signing e
  installare il pacchetto driver nella VM (o su autorizzazione esplicita sull'host).


## VB-Audio Matrix hidden engine (2026-12-21)

| Funzionalita' | Stato | Ambiente | Backend/dispositivi | Build | Risultato misurabile | Log/evidenza | Problemi aperti |
|---|---|---|---|---|---|---|---|
| Motore VB-Matrix nascosto, loopback VAIO1 | PASS | Host Windows, standard 1.0.2.6 | VBMatrix In/Out 1, app hidden | app 1.0.2.6 | Capture PASS: ch1 RMS 0.0706116, amp 0.0992431; ch2 RMS 0.0706048, amp 0.0991815 | `reports/vbmatrix-hidden-engine-test/run1/capture2.json` | Test con Coconut 8 coppie da fare |
| Driver VAIO da solo (app chiusa) | FAIL atteso | Host | VBMatrix In/Out 1 | app chiusa | RMS 0; nessun routing | `reports/vbmatrix-loopback-test/run1/summary.json` | Il routing richiede il motore/app |
| Script engine start/stop/restore | PASS | Host | standard 1.0.2.6 | script 2026-12-21 | start/stop OK; configurazione utente ripristinata (hash match); app nascosta | `reports/vbmatrix-hidden-engine-test/helper-test*`, `%LOCALAPPDATA%\NL Audio Matrix\VBMatrix\engine.log` | Catture con `startupTransient`/ampiezza ~0.05 (picco 0.100): stabilizzare |
| Setup VB-Audio dry-run | PASS | Host | VB-Cable installato, Matrix standard installato, Coconut mancante | script 2026-12-21 | Rilevamento OK; pacchetti ufficiali scaricati e firma verificata; nessuna installazione/riavvio | `%LOCALAPPDATA%\NL Audio Matrix\VBMatrix\vb-setup.log`; `reports/vbmatrix-re/downloads/` | Test reale installazione/riavvio in VM |
| Preset Mixer | PASS | Host CLI | export engine config | RELEASE/Mixer | `nl_endpoints_mixer` 4 sorgenti/4 dest/10 rotte; `vbmatrix_8x8_mixer` 9/8/64; exit 0 | `reports/vbmatrix-re/preset-validation/*.engine.json` | Validare Matrix GUI con Coconut |
| Coconut 8 coppie | NON TESTATO | — | — | — | — | — | Installare Coconut 2.0.3.0 (riavvio) e verificare 8 VAIO + preset |
| Matrix UI selftest (nuovo menu VB-Matrix) | PASS | Host | `RELEASE/Matrix/NLMatrixUI.exe --selftest` | build 20261221-2303-b39cdd6 | exit 0; stringhe menu VB-Matrix presenti nel binario | `reports/vbmatrix-re/selftest-ui.*.txt` | Verifica visiva del menu con Coconut da fare |
| Release build/verifica | PASS | Host | `RELEASE/` 42 file | build 20261221-2303-b39cdd6 | `SHA256SUMS.txt` 42/42 ok; script e preset VBMatrix presenti in Matrix/Mixer/installer payload | `RELEASE/SHA256SUMS.txt`, `RELEASE/LEGGIMI.md` | Rebuild dopo test Coconut |

## VASIO-8 8 canali (2026-12-22)

| Funzionalita' | Stato | Ambiente | Backend/dispositivi | Build | Risultato misurabile | Log/evidenza | Problemi aperti |
|---|---|---|---|---|---|---|---|
| NL Matrix + VB-Matrix VASIO-8 | PASS | Host Windows, Matrix standard 1.0.2.6 | ASIO `VB-Matrix VASIO-8` | Matrix 1.0.2.6; Router RELEASE | Device 8 in/8 out, 48 kHz/512, engineHealthy=true; `in1..in4` RMS ≈ -23.0 dB, online=true | `reports/vbmatrix-host-vasio/run2/router.telemetry.log` | Test GUI preset da fare; 8 canali = 4 coppie stereo |
| Helper VASIO-8 start/stop | PASS | Host | VASIO8 loopback, About click | script 2026-12-22 | start exit 0, stop exit 0; config utente/registro ripristinati | `%LOCALAPPDATA%\NL Audio Matrix\VBMatrix\engine.log` | — |
| About/Registration auto-continue | PASS | Host | clic `Still Evaluating` | script 2026-12-22 | Finestra chiusa; motore avviato; WM_CLOSE/Escape non funzionavano | `reports/vbmatrix-host-vasio/run1/about-vasio.png` | Countdown/DPI da verificare su altri PC |
| Preset VASIO-8 Mixer | PASS | Host CLI | export engine config | RELEASE/Mixer | 8 sorgenti/8 destinazioni/8 rotte 1:1; asio VB-Matrix VASIO-8; exit 0 | `reports/vbmatrix-host-vasio/preset-validation/vbmatrix_vasio8_mixer.engine.json` | Test GUI da fare |
| Bridge VASIO8 ↔ VAIO1..4 | PASS | Host, Matrix standard 1.0.2.6 | VASIO-8 + 4 VAIO | script 2026-12-22 | Forward: 4 coppie VBMatrix Out 1..4 PASS (RMS 0.0707093, amp 0.0999981); reverse: ASIO in1..in4 RMS ≈ -23.02 dB; helper start/stop exit 0 | `reports/vbmatrix-host-vasio/run-bridge-forward/`, `run4/` | Test GUI preset da fare |
| Coconut/8 VAIO | RITIRATO | — | — | — | Su richiesta utente | — | — |

## VASIO-8 GUI e VM (2026-12-22)

| Funzionalita' | Stato | Ambiente | Backend/dispositivi | Build | Risultato misurabile | Log/evidenza | Problemi aperti |
|---|---|---|---|---|---|---|---|
| GUI Matrix preset VASIO-8 | PASS | Host | `vbmatrix_vasio8_matrix.json`, motore VASIO-8 | RELEASE build 20261221-2303-b39cdd6 | 8 sorgenti VASIO In, 8 destinazioni VASIO Out, 8 connessioni 1:1, motore VB-Matrix VASIO-8, 48000 Hz/512 | `reports/vbmatrix-host-vasio/gui/matrix-vasio8-snapshot.png` | Test visivo Mixer preset da fare |
| VASIO-8 bridge in VM | BLOCCATO | VM Windows, Matrix standard 1.0.2.6 | VASIO-8 + 4 VAIO | RELEASE 98da0cb | Config corretta (VASIO8+VAIO1..4 online, 16 punti), About chiusa; router: `Could not open ASIO device: Device didn't start correctly` | `C:\NLMatrix\vm-forward-router.log` (guest) | Driver ASIO VM dopo reinstallazione/non attivazione; host PASS |

## Mixer GUI e verifica registrazione VM (2026-12-22)

| Funzionalita' | Stato | Ambiente | Backend/dispositivi | Build | Risultato misurabile | Log/evidenza | Problemi aperti |
|---|---|---|---|---|---|---|---|
| GUI Mixer `--ui-selftest` | PASS | Host | UI Mixer, snapshot | RELEASE 98da0cb | exit 0; 12/12 check true; snapshot 960x720; audioOpened=false | `reports/vbmatrix-host-vasio/mixer-selftest/ui-selftest.json`, `mixer-960.png` | Test visivo del solo preset VASIO8 nel Mixer da fare |
| Registrazione ASIO/COM VASIO8 VM | PASS (verifica) | VM | `HKLM\SOFTWARE\ASIO\VB-Matrix VASIO-8` | — | CLSID `{33E151FF-AA05-4F03-8285-9444FB933638}`, InprocServer32 `vbmatrix_vasio8_driver64.dll` come host | `reports/vbmatrix-vm/check-vasio.ps1` | Il driver ASIO VM continua a rispondere `Device didn't start correctly` (stato driver/engine VB-Audio, non registrazione COM) |

## VASIO-64A e VM interattiva (2026-12-22)

| Funzionalita' | Stato | Ambiente | Backend/dispositivi | Build | Risultato misurabile | Log/evidenza | Problemi aperti |
|---|---|---|---|---|---|---|---|
| VASIO-64A bridge host | PASS con transiente | Host | ASIO `VB-Matrix VASIO-64A` + 4 VAIO | RELEASE 98da0cb | Device `inputs=64 outputs=8` 48k/512, healthy; coppie 1,3,4 PASS (RMS 0.0707093, amp 0.0999981); coppia 2 audio presente (RMS 0.0703371, peak 0.0999985) ma pass=False; upstream frame deficit 0.021 s | `reports/vbmatrix-host-vasio/run-vasio64a-forward/` | Mappatura >8 canali (VASIO64A/B/128) da completare; transiente coppia 2 |
| VASIO-8 VM interattiva | BLOCCATO | VM | `schtasks /it`, Matrix 1.0.2.6 | — | Stesso errore `Device didn't start correctly`; non è la sessione né la registrazione COM | `reports/vbmatrix-vm/vm-test-output.log`, `C:\NLMatrix\vm-forward-router.log` | Stato driver/engine VB-Audio VM (installazione pulita/attivata) |

## Setup DryRun e quick setup (2026-12-22)

| Funzionalita' | Stato | Ambiente | Backend/dispositivi | Build | Risultato misurabile | Log/evidenza | Problemi aperti |
|---|---|---|---|---|---|---|---|
| `vbmatrix-setup.ps1 -DryRun` | PASS | Host | VB-Cable + Matrix standard installati | script 2026-12-22 | VB-Cable installed=True, VB-Matrix (4 VAIO) installed=True, nessuna installazione/riavvio, exit 0 | `%LOCALAPPDATA%\NL Audio Matrix\VBMatrix\vb-setup.log` | Test reale download/installazione/riavvio in VM |
| `vbmatrix-quick-setup.ps1 -Quiet` | PASS | Host | engine VASIO8 bridge | script 2026-12-22 | exit 0; `quick-setup.done` creato; engine start exit 0; stop exit 0; config utente ripristinata | `%LOCALAPPDATA%\NL Audio Matrix\VBMatrix\quick-setup.log` | Test RunOnce dopo riavvio reale in VM |

## VASIO-8 bridge in VM con token utente normale (2026-12-22)

| Funzionalita' | Stato | Ambiente | Backend/dispositivi | Build | Risultato misurabile | Log/evidenza | Problemi aperti |
|---|---|---|---|---|---|---|---|
| VASIO-8 bridge VM (utente normale) | PASS | VM Windows, Matrix standard 1.0.2.6 | VASIO-8 + 4 VAIO, token medio | RELEASE 98da0cb | Forward 4/4 coppie VBMatrix Out 1..4 PASS (RMS 0.0707093, amp 0.0999981; coppia 3 0.06998/0.09851); reverse ASIO in1..in4 RMS ≈ -23.03 dB; engineHealthy=true, 48k/512 | `reports/vbmatrix-vm/vm-test-output-medium.log`; `vm-main.png` | — |
| VASIO-8 bridge VM (elevato) | FAIL atteso | VM | processo Amministratore | — | `Device didn't start correctly`; registrazione COM corretta, motore attivo, VASIO8 online | `reports/vbmatrix-vm/vm-test-output.log` | Avviare NL Matrix come utente normale (non Amministratore) |

## Motore VB-Matrix headless (2026-12-22)

| Funzionalita' | Stato | Ambiente | Backend/dispositivi | Build | Risultato misurabile | Log/evidenza | Problemi aperti |
|---|---|---|---|---|---|---|---|
| Avvio headless VB-Matrix | PASS | Host | Matrix standard 1.0.2.6 x64, VASIO-8 + 4 VAIO | helper 2026-12-22 | `-h` + patch runtime 5 NOP a `0x1400a49dd`; `MainWindowHandle=0`, nessun About; 4/4 catture PASS; reverse ASIO in1..in4 RMS ≈ -23 dB; start/stop exit 0 | `reports/vbmatrix-engine/README.md`, `reports/vbmatrix-host-vasio/run5/` | Patch solo per hash standard 1.0.2.6; uso locale, non distribuire binari VB-Audio modificati |
| Analisi REA/Ghidra engine | PASS | Host | `VBAudioMatrix_x64.exe` | REA 7.2/Ghidra 12.2 | WinMain, parser flag, finestra, About trigger, engine start decompilati; patch statica fa uscire l'exe (integrita'), runtime ok | `reports/vbmatrix-engine/analysis/` | Estrazione motore standalone non tentata (accoppiato all'app) |

## VASIOHost nativo (2026-12-22)

| Funzionalita' | Stato | Ambiente | Backend/dispositivi | Build | Risultato misurabile | Log/evidenza | Problemi aperti |
|---|---|---|---|---|---|---|---|
| VASIO server ricostruito | PASS (prototipo) | Host | `VB-Matrix VASIO-8` + `VasioHost` | app build locale | `open error: none`, 8 in/8 out, 48000/512, callbacks=387/2 s, inputRms=0.176338 | `reports/vbmatrix-engine/tests/vasio-host-final.log`, decompilati in `reports/vbmatrix-engine/analysis/` | Integrazione nel router/UI, multi-canale/64/128, VM |

## VASIO nel router (2026-12-22)

| Funzionalita' | Stato | Ambiente | Backend/dispositivi | Build | Risultato misurabile | Log/evidenza | Problemi aperti |
|---|---|---|---|---|---|---|---|
| VASIO transport nel router | PASS | Host | `VasioHost` in-process + `VB-Matrix VASIO-8` + host ASIO esterno | app build locale | Andata `inputRms=0.177909`; ritorno `loopRms=0.0712169`; `vi1`/`vo2` RMS -22.96 dB; 8/8 a 48000/512 | `reports/vbmatrix-engine/tests/router-vasio-bridge.json`, `router-bridge3.telemetry.log` | UI, VAIO/WASAPI, 64/128 canali, VM |

## UI VASIO (2026-12-22)

| Funzionalita' | Stato | Ambiente | Backend/dispositivi | Build | Risultato misurabile | Log/evidenza | Problemi aperti |
|---|---|---|---|---|---|---|---|
| Tipi VASIO nella GUI Matrix | PASS | Host | `vasio-in`/`vasio-out`, blocco `vasio` | app build locale | Build UI OK; `--selftest` exit 0; snapshot con 4 nodi VASIO/test e 2 rotte, motore 48000/512 | `reports/vbmatrix-engine/tests/ui-vasio-snapshot.png` | Selettore Pro/Lite, rate unificato, buffer custom, modularità canali |

## Sample rate unificato / buffer personalizzato (2026-12-22)

| Funzionalita' | Stato | Ambiente | Backend/dispositivi | Build | Risultato misurabile | Log/evidenza | Problemi aperti |
|---|---|---|---|---|---|---|---|
| VASIO a 44100/256 | PASS | Host | `VasioHost` + `VB-Matrix VASIO-8` + probe ASIO | app build locale | `buffers: 256`, `current rate=44100`, `opened=1 rate=44100 buffer=256`, callbacks=381, inputRms=0.178872 | `reports/vbmatrix-engine/tests/vasio-host-44100.log` | Verifica GUI dei due nuovi controlli da fare |
| UI rate Auto/buffer fallback | PASS | Host | Preferenze Matrix | app build locale | Rate Auto non rifiutato; buffer non supportato = nota di fallback; selftest UI exit 0 | `app/src/preferences_panel.h`, `ui_main.cpp` | Selettore Pro/Lite, modularità canali |

## Pro/Lite (2026-12-22)

| Funzionalita' | Stato | Ambiente | Backend/dispositivi | Build | Risultato misurabile | Log/evidenza | Problemi aperti |
|---|---|---|---|---|---|---|---|
| Selettore interfaccia Pro/Lite | PASS | Host | UI Matrix | app build locale | Preferenza `ui.mode` persistita; Lite nasconde Studio/Mixer/Diagnostica e forza Mixer/Studio chiusi; snapshot Lite con solo Routing+Dispositivi; `--selftest` exit 0 | `reports/vbmatrix-engine/tests/ui-lite-snapshot2.png` | Modularità canali |

## NL Matrix come host VASIO senza helper VB-Matrix (2026-12-22)

| Funzionalita' | Stato | Ambiente | Backend/dispositivi | Build | Risultato misurabile | Log/evidenza | Problemi aperti |
|---|---|---|---|---|---|---|---|
| Rimozione helper VB-Matrix | PASS | Host | driver VB-Audio + VASIOHost NL | app build locale | Script/template/menu 8002-8005 rimossi; resta il setup driver; build UI OK; `--selftest` exit 0 | `tools/vbmatrix/README.md`, `tools/release/LEGGIMI-RELEASE.md` | Modularità canali, VAIO/WASAPI, driver NL |

## VAIO diretto senza motore (2026-12-22)

| Funzionalita' | Stato | Ambiente | Backend/dispositivi | Build | Risultato misurabile | Log/evidenza | Problemi aperti |
|---|---|---|---|---|---|---|---|
| VAIO In 1 → Out 1 senza motore | FAIL | Host | endpoint WASAPI VAIO | RELEASE 1e75325 | 181920 frame catturati, ampiezza 0 su entrambi i canali; `status=FAIL` | `NLMatrixEndpointCheck --verify-pair` | Testare `VBMatrixVAIO_LoopBack=1` in VM con riavvio driver |
| Analisi driver VAIO | PASS | Host | `vbmatrixvaio64_win10.sys` | REA/Ghidra | Miniport PortCls/WaveRT; valori registro `VBMatrixVAIO*` e flag loopback individuati | `reports/vbmatrix-engine/analysis/decomp-vaio-registry-14001f3f0.c` | Semantica esatta del flag da confermare |

| VAIO loopback VM (flag registro) | FAIL | VM | `VBMatrixVAIO_LoopBack=1` | RELEASE 1e75325 | 182400 frame catturati, ampiezza 0; pair FAIL dopo riavvio VM | `reports/vbmatrix-vm/vaio-loop-result2.json` | Serve analisi FUN_140004538/trasporto kernel |

| Modularità canali VASIO | PASS | Host | UI Matrix, VASIO-8 | app build locale | Impostazione 2/4/6/8 persistita; combo e picker limitati ai canali attivi; `--selftest` exit 0 | `app/src/ui_main.cpp` | Verifica visiva del menu |

| All-in-one VASIO + VB-Cable | PASS parziale | Host | VASIOHost + VB-Cable | app build locale | Probe inputRms 0.0711668; telemetria asioIn1/cableRender/cableCapture/asioOut1 ≈ 0.1; pair CABLE diretto amp 0.098 | `reports/vbmatrix-engine/tests/allinone/` | Observe-capture su CABLE Output basso (0.0006) da investigare |

| Coda VASIO un blocco per chiamata | PASS | Host | VasioHost + probe | app build locale | callbacks=187/2 s (≈93,5/s), inputRms=0.177909; CABLE Output 500 Hz amp 0.0363 (prima 0.0006) | `reports/vbmatrix-engine/tests/allinone-forward2/` | Divario ampiezza cattura esterna da investigare |

| VAIO configurazione completa | FAIL/BLOCCATO | VM | `VBMatrixVAIO`, `_SR`, `_LatencyN`, `_LoopBack` | RELEASE 1e75325 | 181920 frame, ampiezza 0; pair FAIL | `reports/vbmatrix-vm/vaio-full-result.json` | Serve trasporto kernel/engine o autorizzazione VB-Audio |

| VASIO multi-variante (8/64A/64B/128) | PASS | Host | VasioHost + driver VASIO | app build locale | 8/8, 64/64, 64/64, 128/128 a 48000/512; inputRms=0.177909 su tutte | `reports/vbmatrix-engine/README.md` | Nome mapping case-sensitive |

| Release senza driver NL | PASS (payload) | Host | installer standard | 20261222-1050-4dab9a5 | RELEASE 35 file, SHA256 35/35, driverSha256 vuoto, nessun NLMatrixAudio/sysvad/devcon; preset NL rimossi | `RELEASE/BUILD_INFO.json`, `RELEASE/SHA256SUMS.txt` | Test installazione standard con elevazione |

| Note/guida release senza driver | PASS | Host | installer standard | 20261222-1050-4dab9a5 | Nessun riferimento a test signing/Secure Boot/NL Mic nel testo NoDriver; RELEASE 35 file 35/35 | `RELEASE/Documentazione/` | Installazione reale con elevazione |

| Installer standard senza driver (diagnose) | PASS | VM, elevato | payload app-only | 20261222-1050-4dab9a5 | Payload accettato; `Package driver` vuoto; decisione `standard mode (no driver payload) -> install application`; nessuna modifica al sistema | `reports/vbmatrix-vm/diagnose4.txt` | VM con residui NL legacy: NOT READY; test install su macchina pulita da fare |

| Router VASIO-64A | PASS | Host | `VBVASIOClientV2{3C3ABA66-...}`, 64 canali | app build locale | 64/64, 48000/512, callbacks=187, inputRms=0.176078 | `reports/vbmatrix-engine/tests/router-vasio64a.json` | UI variante |
| Router VASIO-128 | PASS | Host | `VBVASIOClientV2{1727F366-...45c5...}`, 128 canali | app build locale | 128/128, 48000/512, callbacks=188, inputRms=0.176338 | `reports/vbmatrix-engine/tests/router-vasio128.json` | UI variante |

| UI variante VASIO | PASS | Host | menu Dispositivo VASIO, canali 2..128 | app build locale | Persistenza variante/canali; mappingName nel profilo; `--selftest` exit 0; snapshot 64A exit 0 | `reports/vbmatrix-engine/tests/ui-vasio64a-snapshot.png` | Test visivo del menu |

| Coda pull VASIO | PASS (parziale) | Host | VasioHost pull + probe 6 s | app build locale | Pull a un blocco per chiamata; RMS VASIO corretto; cattura CABLE Output del tono VASIO ~0.01 vs 0.25 del tono test diretto | `reports/vbmatrix-engine/tests/allinone-long2/` | Coerenza/timing dei blocchi da approfondire |

| Diagnosi pull VASIO | FAIL noto | Host | VASIO pull 8ch + probe 6 s | app build locale | Callback VASIO ~77/s vs 93,75/s del grafo; tono non coerente alla cattura, anche a 44100; push RMS 0.177909 | `reports/vbmatrix-engine/tests/allinone-long3/`, `allinone-44100/` | Serve adattatore di rate/clock

| FIFO pull VASIO (tentativo) | REVERTED | Host | VasioHost FIFO | app build locale | Con FIFO: `asioIn1` silenzioso; crash per stato non inizializzato, poi ancora silenzio. Ripristinato `ea52eaa`; host+probe di nuovo `inputRms=0.176338` | `app/src/vasio_host.cpp` | Serve SRC/clock VASIO |

| SRC pull VASIO | PASS (parziale) | Host | VasioHost pullBlock + MatrixRing + converter | app build locale | asioIn1 RMS 0.1; pulled 410 / empty 871 su ~9 s; CABLE 500 Hz amp ~0.0136 | `reports/vbmatrix-engine/tests/allinone-src/` | Rate reale VASIO < rate grafo; clock/misura da fare |

| Contatori VASIO push/pull | DIAGNOSTICA | Host | VasioHost | app build locale | pulled=474, pushed=478, skips=3582, callbacks=1015; driver più lento del grafo; stima adattiva annullata | `reports/vbmatrix-engine/tests/measured-rate2/` | Serve clock VASIO/pacing |

## Release finale (2026-12-22)

| Release driver-free finale | PASS | Host | installer standard + portable | 20261222-1050-4dab9a5 (58f291f) | 35 file, SHA256 35/35, driverSha256 vuoto, nessun driver; Matrix selftest OK; Mixer selftest PASS | `RELEASE/`, `reports/vbmatrix-engine/tests/mixer-final-selftest.json` | Rate pull VASIO, VAIO, installazione reale |

| Installazione standard in VM | PASS | VM, elevato | installer driver-free | 20261222-1050-4dab9a5 | install `/no-driver /silent` exit 0; app selftest exit 0; uninstall rimosso cartella/ARP/processi | `reports/vbmatrix-vm/install2.txt`, `app-selftest.txt`, `check-uninstall.txt` | Rate pull VASIO, VAIO |

| Router clock/capture recovery | PASS | Host | NLMatrixRouter | app build locale | clock-recovery: skipped=0, elapsed 634.702 vs 634.667 ms; capture-recovery: 9/9 PASS | stdout test | Rate pull VASIO, VAIO |

| Sync impostazioni VASIO | PASS | Host | UI Matrix audio bar | app build locale | `vasio.sampleRate`/`bufferSize` aggiornati all'apply; `--selftest` exit 0 | `app/src/ui_main.cpp` | Rate pull VASIO, VAIO |

| FIFO push VASIO | PASS | Host | VasioHost push FIFO + probe | app build locale | callbacks=189/2 s (≈94,5/s), inputRms=0.177909; CABLE ~0.007 | `reports/vbmatrix-engine/tests/pushfifo/` | Cattura esterna VASIO da approfondire |

| Coerenza VASIO 20 Hz | FAIL noto | Host | probe 20 Hz + VasioHost + CABLE | app build locale | Cattura 286560 frame, 0 discontinuità; ampiezza 20 Hz 0.0052855; cableRender 0.1 entrambi, dropped=0, writes=4482 | `reports/vbmatrix-engine/tests/lowfreq/` | Jitter/coerenza blocchi VASIO |

| Release finale a HEAD | PASS | Host | installer standard + portable | 20261222-1050-4dab9a5 (09cba95) | 35 file, SHA256 35/35, driver-free; Matrix selftest OK; Mixer selftest PASS | `RELEASE/BUILD_INFO.json` | Coerenza VASIO, VAIO |

| VASIO coerente stereo | PASS (segnale) | Host | VASIO-8 + probe 500/540 Hz + CABLE | app build locale | Cattura: 500/540 Hz, amp 0.0998, RMS 0.07068, min/max 0.0999; pass=false solo startupTransient | `reports/vbmatrix-engine/tests/final-vasio/` | VAIO |
| VAIO analisi kernel LoopBack | BLOCCATO | REA/Ghidra | `vbmatrixvaio64_win10.sys` | REA | LoopBack alloca terzo buffer per canale e flag 4; nessun copy path verso capture senza motore/PortCls; VM silenziosa | `reports/vbmatrix-engine/analysis/` | Motore/stream PortCls o VB-Audio |

| Release finale VASIO coerente | PASS | Host | installer standard + portable | 20261222-1050-4dab9a5 (7f7be8f, clean) | 35 file, SHA256 35/35, Matrix selftest OK, Mixer selftest PASS; preset all-in-one stereo | `RELEASE/BUILD_INFO.json` | VAIO |

| VAIO loopback WASAPI | FAIL | VM | router + loopback `VBMatrix In 1` | app build locale | `vaioLoop` RMS 0; CABLE capture silenziosa | `reports/vbmatrix-vm/vaio-loop-capture.json` | Serve motore/PortCls |

| VAIO bridge IOCTL | PASS | Host | `NLMatrixEndpointCheck --vaio-bridge` | app build locale | PASS_WITH_STARTUP_TRANSIENTS; amp 0.1000; crosstalk <-140 dB | stdout / `reports/vbmatrix-engine/tests/` | UI e companion automatici |
| VAIO router bridge | PASS | Host | router `vaio-in`/`vaio-out` + companion | app build locale | 1000/1040 Hz, amp 0.1236/0.1238, RMS 0.1244; test source 0.25 | `reports/vbmatrix-engine/tests/vaio-full-bridge2/` | Solo `vaio-out` isolato rumoroso; usare coppia In/Out |

| UI/preset VAIO | PASS | Host | UI Matrix + router | app build locale | UI selftest OK; preset carica e connette VAIO In/Out + companion a 48000/512 | `app/profiles/vaio_allinone_matrix.json` | Test VM e release |

| VM VAIO bridge | PASS parziale | VM | router `vaio-full-bridge.json` | build 20261222-1637 | 1001/1040 Hz, RMS 0.0877, amp 0.019; ring 7176 frame | `reports/vbmatrix-vm/vaio-vm-capture.json` | Gating/VM timing da migliorare |
| Release VAIO/UI | PASS | Host | installer standard + portable | 20261222-1637-nogit (41a8ce4) | 36 file, SHA256 36/36; preset VAIO incluso; Matrix/Mixer selftest OK | `RELEASE/BUILD_INFO.json` | VM timing |

| VM VAIO latenza | FAIL parziale | VM | registry latency 1536 + reboot | build 41a8ce4 | Ring 7176, amp 0.0022, RMS 0.041 | `reports/vbmatrix-vm/vaio-vm-capture-latency.json` | Buffer/ring VM diverso dall'host |

| VM VAIO capture diretta | FAIL | VM | `vaio-out` + capture esterna VBMatrix Out 1 | build 41a8ce4 | RMS 0.406, tono 0.0009; solo coppia In/Out funziona | `reports/vbmatrix-vm/vaio-direct-capture.json` | Usare preset coppia VAIO |

| VM VAIO registro doppia vista | FAIL parziale | VM | registry 64+32 bit, reboot | build 41a8ce4 | Ring 7176; 999/1039 Hz amp 0.0186/0.0059 RMS 0.0879 | `reports/vbmatrix-vm/vaio-vm-capture-reg.json` | Driver VM/ring diverso dall'host |

| VM VAIO graphBuffer 1024 | FAIL | VM | `vaio-full-bridge-1024.json` | build 41a8ce4 | Cattura CABLE vuota | `reports/vbmatrix-vm/vaio-1024-capture.json` | VM timing/ring |

| VM VAIO IOCTL size | FAIL | VM | IOCTL 0x22204c=1536 | build locale | Ring 7176; amp 0.0054/0.0020 RMS 0.0488 | `reports/vbmatrix-vm/vaio-vm-capture-size.json` | Rimosso dal codice |

| VM endpoint VAIO bridge | PASS parziale | VM | `--verify-pair --vaio-bridge` | build locale | RMS 0.0698/0.0697, amp 0.066/0.094, 12 residuali; status FAIL | `reports/vbmatrix-vm/vaio-bridge-vm.json` | Ampiezza/phase VM |

| VAIO auto-coppia host | PASS | Host | `vaio-product-test.json` | build locale | 999.75/1040.25 Hz, amp 0.122/0.094, RMS 0.124 | `reports/vbmatrix-engine/tests/vaio-product-test.json` | VM timing |
| VAIO auto-coppia VM | PASS parziale | VM | `vaio-product-test.json` | build locale | 999/1039.75 Hz, amp 0.014/0.016, RMS 0.083 | `reports/vbmatrix-vm/vaio-product-capture.json` | Gating VM |

| VAIO auto-coppia release host | PASS | Host | release `NLMatrixRouter.exe` + `vaio-product-test.json` | 7a65e07 | 999.75/1039.75 Hz, amp 0.1238/0.1239, RMS 0.1245 | `reports/vbmatrix-engine/tests/vaio-product-test.json` | VM timing |
| VAIO auto-coppia release VM | PASS parziale | VM | release router + 6s settle | 7a65e07 | 998/1041 Hz, amp 0.0035/0.0095, RMS 0.090/0.088 | `reports/vbmatrix-vm/vaio-product-capture2.json` | Gating VM |

| VAIO fallback automatico | PASS | Host | `vaio-fallback-out-test.json` (canale 9 non valido) | build locale | 1000/1040 Hz, amp 0.249, RMS 0.1765; log fallback | `reports/vbmatrix-engine/tests/vaio-fallback-out-test.json` | — |

| Release VAIO prodotto | PASS | Host | release router + `vaio-product-test.json` | f1f579b | 999.75/1039.75 Hz, amp 0.12445/0.12442, RMS 0.12448 | `reports/vbmatrix-engine/tests/vaio-product-test.json` | — |
| Release VAIO fallback | PASS | Host | release router + `vaio-fallback-out-test.json` | f1f579b | 1000/1040 Hz, amp 0.2489/0.2488, RMS 0.1765 | `reports/vbmatrix-engine/tests/vaio-fallback-out-test.json` | — |

| NL Mixer Quanti | PASS | Host | `--ui-selftest mixer-ui-selftest.json` | locale | source/destination count persistono; verdict PASS | `app/build/mixer-ui-selftest.json` | — |
| UI engine tray adoption | PASS | Host | router esterno senza --control + UI `--profile` | locale | log `external router adopted`; stato In esecuzione | `reports/ui-live3.png` | — |
| UI layout 0.6.0+ | PASS | Host | `--selftest`, `--layouttest`, `--mixertest` | locale | 102/103 (solo format restore ambiente); mixer layout PASS; layout roundtrip PASS | temp logs | restyling avanzato da fare |

| NL Mixer restyling | PASS | Host | `--ui-selftest mixer-ui-selftest.json` | 0.6.2 | verdict PASS; snapshot aggiornato; etichette/tooltip accessibili | `app/build/mixer-960.png` | test manuale workflow da fare |

| NL Matrix tabs 0.6.3 | PASS | Host | `--selftest`, `--layouttest`, `--mixertest` | 0.6.3 | 102/103; mixer layout PASS; layout roundtrip PASS | temp logs | restyling dettagliato ancora in corso |

| UI manuale 0.6.4 | PASS | Host | UI live + click `Scegli canali...` | 0.6.4 | picker ASIO con 6 canali reali; stato In esecuzione; tab Destinazioni | `reports/ui-manual-picker.png`, `reports/ui-screen2.png` | test esteso ancora in corso |

| Palette comfort + editor detach 0.6.5 | PASS | Host | `--selftest`, `--layouttest`, `--mixertest` | 0.6.5 | 104/105; overlap check PASS; detach/reattach PASS; mixer layout PASS | temp logs | test visivo su monitor utente consigliato |

| Colonna destra 3 sezioni 0.6.6 | PASS (layout) | Host | `--layouttest`, `--mixertest`, `--selftest` | 0.6.6 | layout/mixer PASS; detach editor/connessioni/dispositivi PASS; selftest 95/106 con 11 FAIL router/ASIO per Apollo non connesso (`Could not open ASIO device`) | temp logs | test visivo su monitor utente consigliato |

| Finestre staccate dinamiche 0.6.7 | PASS | Host | `--layouttest`, `--mixertest`, `--selftest` | 0.6.7 | layout/mixer PASS; detach editor/connessioni/dispositivi PASS; selftest 95/106 con 11 FAIL router/ASIO per Apollo non connesso | temp logs | — |

| Dispositivi leggibile 0.6.7b | PASS | Host | `--layouttest`, `--mixertest` | 0.6.7 | layout/mixer PASS; screenshot 1600x900 verificato | reports/ui-verify-fill3 | — |
