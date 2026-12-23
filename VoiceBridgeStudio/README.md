# VoiceBridge Studio — handoff NL Audio Matrix / NL Audio Mixer

Questa cartella è il pacchetto di passaggio per integrare il motore di **NL Audio Mixer** (evoluzione di obs-asio / atkPlugins) e i canali **Apollo** nella web app `https://voicebridge.nicolalanci.com`.

## Cosa contiene

- `HANDOFF.md` — contesto completo, architettura, decisioni e prossimi passi per l'agente che riprende il lavoro.
- `ENGINE_REFERENCE.md` — comandi, formati JSON, inventario canali Apollo, ReaRoute, controllo del router, telemetria.
- `WEB_INTEGRATION.md` — API/architettura proposta per esporre i singoli canali Apollo alla UI web.
- `source/` — copia dei sorgenti chiave del motore e del mixer (riferimento autonomo; il progetto completo resta in `K:\AI\NL Audio Matrix`).
- `presets/` — profili ReaRoute, VASIO, VAIO e all-in-one già pronti.
- `MANIFEST.md` — elenco file copiati con SHA-256.
- `samples/` — esempi di config/API.

## Percorso rapido

1. Leggi `HANDOFF.md` (10 minuti).
2. Apri `ENGINE_REFERENCE.md` per i comandi reali e il formato dei canali Apollo.
3. Segui `WEB_INTEGRATION.md` per l'API web e il modello di sessione.
4. Usa `source/` solo come riferimento: la build ufficiale resta nel repository principale.

## Stato al passaggio

- Versione: **NL Audio Matrix 0.6.0**, release ufficiale driver-free.
- Commit: `db865ff` (tag `v0.6.0`).
- Eseguibili ricreati e pubblicati su GitHub Releases.
- Engine: `NLMatrixRouter.exe` (JUCE ASIO/WASAPI), GUI: `NLMatrixUI.exe` e `NL Audio Mixer.exe`.
- Apollo testata su host: `Universal Audio USB` con 10 ingressi e 6 uscite (nomi sotto).

## Regole importanti

- Non modificare i driver UAD, VB-Audio o REAPER senza autorizzazione.
- Non copiare codice/asset proprietari di REAPER o VB-Audio: usare solo comportamento osservato e implementazione originale.
- La web app non deve parlare direttamente con il driver ASIO: il processo `NLMatrixRouter.exe` possiede il device; la web app parla con un backend di controllo.
- ReaRoute ASIO è già predisposto come driver opzionale: non serve un driver NL.

## Aggiornamento 0.6.2

- NL Mixer ristilizzato (pannelli Sorgenti/Uscite, contatori, etichette SEND/MUTE/MON/Opzioni/MIX-MINUS, tooltip accessibili, card uscite non troncate).
- Sorgenti in `source/` aggiornate alla versione 0.6.2.

## Aggiornamento 0.6.3

- NL Matrix: pannello sinistro a tab Sorgenti / Destinazioni / Bus, contatori, clamp dei campi, etichette guadagno dB.

## Aggiornamento 0.6.4

- Fix etichetta guadagno duplicata; verifica manuale del picker canali ASIO.

## Aggiornamento 0.6.5

- Palette comfort, sezioni Sorgenti/Destinazioni/Bus separate e editor staccabile in finestra.

## Aggiornamento 0.6.6

- Colonna destra a tre sezioni staccabili (Misuratori, Connessioni, Dispositivi); editor staccato senza sovrapposizioni; dispositivi responsive.

## Aggiornamento 0.6.7

- Finestre staccate dimensionate sul contenuto; editor e dispositivi senza spazio vuoto eccessivo; dettagli dispositivi separati.
