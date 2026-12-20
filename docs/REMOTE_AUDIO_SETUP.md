# Sessioni remote, sample rate e buffer

Aggiornato 17 novembre 2026. Focusrite e' la scheda di prova attuale;
la configurazione del motore resta generica per ASIO/WASAPI e per piattaforma.
Non impostare automaticamente default Windows, REAPER o Console.

**Banco attuale: VM TESTNLMATRIX**, autorizzata dall'utente per gli esperimenti.
Driver originale VB-CABLE3.3.1.7 firmato, TESTSIGNING disattivato; FocusriteASIO
48k/256 acquisita senza aprire output. Routing/gain/mute/N-1/SRC44.1->48 e
microfono virtuale stereo Chrome verificati. I transitori iniziali sono dichiarati;
la chiamata a una piattaforma remota e il soak lungo restano da eseguire.
Il vecchio driver2014 host sotto resta invariato e non blocca il laboratorio VM.

La consegna parallela contiene `Matrix/NLMatrixUI.exe` e
`Mixer/NL Audio Mixer.exe`0.2.0. Aprire i rispettivi profili nella GUI corretta;
avviare un solo engine sullo stesso invio. La VM riceve due collegamenti desktop
da `Install-ParallelApps.Guest.ps1`, senza rimuovere la vecchia installazione.

## Uso quotidiano con driver Windows esistenti — versione 0.2.0

Non e' richiesto il driver NL di test: usare gli endpoint dei driver gia'
installati. Nel collaudo corrente VB-CABLE funziona con client render/capture
normali, senza OBS e senza avviare il pannello VB. Per VB-Matrix non assumere
che In n sia collegato a Out n: il routing del suo motore deve essere noto.
Nessun driver viene rinominato, patchato, installato o inserito nella portable.

**Limite host rilevato:** il PC carica il driver VB-CABLE **1.0.3.5 del 2014**
(`vbaudio_cable64_win7.sys`), diverso dal pacchetto Win10/11 3.3.1.7 del 2024
presente nei riferimenti. Toni e canali passano, ma la continuita' stretta ha
evidenziato salti di fase anche con client interamente nativo, senza NL/JUCE.
Non e' un PASS per sessioni professionali lunghe e non prova un difetto del
pacchetto nuovo. L'aggiornamento sul PC richiede approvazione, backup/punto di
ripristino ed eventuale riavvio; non viene eseguito dalla portable. Il fornitore
documenta l'uso del setup ufficiale e il riavvio nel
[manuale VB-CABLE](https://vb-audio.com/Cable/VBCABLE_ReferenceManual.pdf).

1. Aprire **Connessione**. Scegliere ASIO o capture Windows, dispositivo,
   primo canale e conteggio. Il primo canale ASIO mostrato come 1 corrisponde
   all'indice 0 del buffer; la cattura Windows conserva la selezione esplicita.
2. Scegliere il render Windows virtuale di invio. La finestra mostra un capture
   candidato; e' un abbinamento da verificare, non una garanzia basata sul nome.
3. Scegliere ritorno diretto per ascoltare dalla scheda attraverso la piattaforma;
   il mixer non richiede un processo remoto e non aggiunge monitor software.
   In alternativa scegliere processo o capture separato: il ritorno viene
   escluso dall'invio. Il capture del cavo d'invio non va usato come ritorno.
4. In **Dispositivi** scegliere frequenza, buffer e Low/Balanced/Safe. Auto
   segue ASIO; con Solo Windows il grafo usa il suo clock. Lo stato mostra
   il formato effettivo anche senza ASIO, e il tooltip indica il periodo di
   blocco distinguendolo dalla latenza totale.
   Le uscite Windows hanno inoltre una coda WASAPI nativa richiesta di20/50/100ms
   in Low/Balanced/Safe, distinta dal buffer ASIO e dal ring del grafo. La
   diagnostica riporta la dimensione effettivamente concessa da Windows; Safe
   offre margine per VM/USB e aumenta la latenza. SRC gestisce i clock separati.
5. Nel menu **Profili**, salvare o caricare il progetto. Caricare un profilo
   lascia il motore fermo fino ad Avvia. I profili con uscite ASIO esplicite
   richiedono conferma; PANIC silenzia tutte le destinazioni.

Capture/loopback/render dispongono di recovery asincrono. Canali o formati non
compatibili restano offline; nessun canale viene sostituito con un altro. Le
periferiche richieste ma offline sono indicate nello stato della GUI, anche
quando il clock del grafo continua. SRC adattivo WASAPI resta attivo anche
a frequenze nominali uguali, perche' i clock non sono assunti comuni.

`NLMatrixEndpointCheck.exe --probe` mostra identita' persistenti, formati
condivisi e sessioni attive. `--verify-pair --render ... --capture ...` invia
toni su una coppia selezionata e misura il capture reale, senza usare loopback
del render. Rifiuta endpoint occupati. Il programma di diagnostica si trova
nella portable; `tools/Test-SignedEndpointRoute.ps1` nel repository verifica
il percorso motore NL -> render -> driver -> capture indipendente.

## Invio e ritorno

Per un ritorno diretto nelle cuffie: usare Quick Connect o una configurazione
con sola sorgente locale e invio. Sorgente = ingresso fisico scelto, destinazione
render = endpoint virtuale scelto; nella piattaforma selezionare il capture
corrispondente come microfono e l'uscita fisica per l'ascolto. Non occorre
catturare il ritorno nel mixer. Il monitor software NL resta spento/silenziato.

Quando il ritorno serve anche nel mixer, aggiungere una sorgente processo o
un capture dedicato. Escluderla dalla destinazione che rimanda l'audio alla
stessa sessione (mix-minus), lasciandola nelle altre destinazioni volute.
Il capture del cavo usato per l'invio contiene il proprio mix, non il ritorno.

| Piattaforma | Scelta input | Ritorno | Limite da verificare |
| --- | --- | --- | --- |
| SessionLinkPRO in Chrome | Capture Windows corrispondente all'invio NL | Output della pagina sulla scheda fisica, o ritorno dedicato | Mono/stereo/dual-mono in base alla sessione; la piattaforma indica 48 kHz per problemi di trasmissione |
| Cleanfeed in Chrome | Ingranaggio accanto all'audio locale, dispositivo capture scelto | Uscita fisica o cattura processo/dedicata | Voce mono o musica stereo sono scelte della piattaforma |
| Source-Connect | Dispositivi/driver offerti dalla versione installata | Diretto alla scheda quando disponibile | Nelle versioni con ASIO non assumere che due host condividano il driver; verifica richiesta |
| Altre app/browser | Capture/render enumerati, scelti dall'utente | Percorso diretto o dedicato | Verifica per app: formati, esclusivita', ritorni e permessi |

Process capture usa PID/albero di processi Windows: non e' un selettore di
scheda browser. Due pagine nella stessa istanza Chrome possono condividere
processi audio; il titolo finestra non prova l'isolamento del flusso. Per sessioni
simultanee isolate servono ritorni su endpoint distinti, oppure istanze/processi
separati la cui separazione sia provata. Non promettere N-1 separati per scheda
basandosi soltanto su `chrome.exe`. Nessuna estensione o automazione di tab
e' stata introdotta in questo incremento.

Fonti primarie consultate:
[SessionLinkPRO supporto](https://www.sessionlinkpro.com/?page_id=30),
[Cleanfeed FAQ](https://cleanfeed.net/faq),
[Source-Connect ASIO Windows](https://support.source-elements.com/source-connect-4-hub/using-an-asio-driver-on-windows),
[Microsoft process loopback](https://learn.microsoft.com/en-us/samples/microsoft/windows-classic-samples/applicationloopbackaudio-sample/).
La compatibilita' delle chiamate reali non e' ancora stata collaudata qui.

## Tre domini di formato e buffering

1. Scheda ASIO: Auto segue rate e buffer del driver. Manuale e' una scelta
   esplicita dell'utente; leggere formato realmente aperto e fallback dai meter.
   Non forzare 48 kHz sulla scheda per farla coincidere con un browser.
2. Grafo: in modalita' ASIO segue il master; in Solo Windows ha clock proprio,
   default 48 kHz/256. I limiti dello scheduler indipendente non si applicano
   ai formati ASIO, per esempio 192 kHz/64 resta valido se offerto dal driver.
3. Endpoint/app: ogni dispositivo ha formato, clock e buffer propri. Il motore
   usa SRC per il rapporto nominale e compensazione del drift sui percorsi
   asincroni esistenti. I buffer di rete/browser restano della piattaforma;
   il mixer non li controlla. I formati diversi non rendono bit-perfect il percorso.

| Sample rate | 64 campioni | 128 campioni | 256 campioni | 512 campioni |
| --- | ---: | ---: | ---: | ---: |
| 44.1 kHz | 1.45 ms | 2.90 ms | 5.80 ms | 11.61 ms |
| 48 kHz | 1.33 ms | 2.67 ms | 5.33 ms | 10.67 ms |
| 96 kHz | 0.67 ms | 1.33 ms | 2.67 ms | 5.33 ms |

Sono periodi di blocco (`campioni / Hz`), non latenza totale o round-trip.
La latenza include hardware, eventuale SRC, riempimento operativo dei ring,
code render/capture, audio engine Windows e rete/app. La capacita' del ring
e' un margine di sicurezza, non la latenza di funzionamento. Low/Balanced/Safe
esprimono politiche di riempimento; modificare un numero ASIO non cambia da solo
tutti i buffer della catena. Riferimento: `ENGINE_V2.md`.

## Prove e criteri

`tools/Test-CaptureReadOnly.ps1` acquisisce solo verso un sink null: nessuna
uscita fisica/virtuale e nessun WAV. Parametri input e canali sono espliciti;
ASIO usa Auto, la cattura WASAPI usa un grafo 48 kHz/256 con SRC del backend.
Verifica apertura, callback, formato effettivo, zero output ASIO e incremento
di drop/underrun dopo 1 s di warmup. La permanenza del processo REAPER non
dimostra che la sua riproduzione non abbia avuto interruzioni.

`tools/Test-GraphFormats.ps1` prova 44.1/48/96 kHz e 64/128/256/512 campioni
con generatori e sink null. Conta separatamente le scadenze perse; un WARN
temporale non viene descritto come assenza di dropout. Non cambia il formato
della Focusrite e non dimostra la latenza delle piattaforme.

Per la chiamata reale servono: microfono/segnali distinti per canale, ricezione
verificata dall'altro capo, ritorno senza rientrare nel proprio invio, monitor
senza duplicazioni, stabilita' lunga e misurazione della latenza end-to-end.
Risultati reali della sessione e percorsi delle evidenze: `../reports/TEST_STATUS.md`.
