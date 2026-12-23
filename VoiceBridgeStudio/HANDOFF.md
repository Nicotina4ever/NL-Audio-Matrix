# HANDOFF — NL Audio Mixer / NL Audio Matrix → VoiceBridgeStudio

## 1. Obiettivo

Portare la gestione di **NL Audio Mixer** (storicamente obs-asio / atkPlugins) dentro l'applicazione web `https://voicebridge.nicolalanci.com`, permettendo all'utente di:

- selezionare i singoli canali della scheda **Apollo** (ingressi e uscite ASIO);
- esporli/instradarli verso la sessione remota (render/capture Windows, VB-Cable, ReaRoute);
- salvare e riprendere sessioni;
- monitorare livelli e stato del motore;
- usare ReaRoute già predisposto, senza dipendere dal driver NL non firmato.

## 2. Architettura attuale (verificata sul repository)

```
NLMatrixUI.exe / NL Audio Mixer.exe  (GUI + editor progetto)
        |  scrive JSON (EngineController::exportConfig)
        v
NLMatrixRouter.exe  (motore audio, JUCE ASIO + WASAPI)
        |  ASIO: Universal Audio USB / ReaRoute ASIO (x64) / ...
        |  WASAPI: render/capture/loopback, VB-Cable, VAIO, VASIO
        v
driver ASIO Apollo / driver virtuali / endpoint Windows
```

- `NLMatrixRouter.exe` è l'unico proprietario dei device audio; la GUI non apre l'ASIO.
- `NL Audio Mixer.exe` (sorgente `source/mixer_main.cpp`) è l'editor rapido: costruisce un `ProjectModel`, lo valida, esporta il config del router e avvia/ferma il motore.
- `NLMatrixUI.exe` (sorgente `source/ui_main.cpp`, non copiato per dimensioni) è la GUI matrice completa.
- `source/router_main.cpp` contiene il motore: grafo N×M, ASIO/WASAPI, VASIO, VAIO, bus, mix-minus, telemetria.
- `source/matrix_engine.h` contiene ring SPSC, rate converter e primitive del grafo.
- `source/mixer_remote_setup.h` contiene il wizard di sessione remota (`RemoteSetupSpec`, `makeRemoteProject`).
- `source/mixer_panel.h` contiene il pannello mixer (strip, fader, mute/solo, monitor, mix-minus, detach).

## 3. Canali Apollo (host di riferimento)

Comando reale eseguito:

```powershell
NLMatrixRouter.exe --asio-info "Universal Audio USB"
```

Risposta osservata:

```
Universal Audio USB: inputs=10 outputs=6 currentRate=48000 defaultBuffer=256 rates=44100,48000,88200,96000,176400,192000 buffers=8,16,32,64,128,256,512,1024,2048
  in 0 MIC/LINE/HIZ 1
  in 1 MIC/LINE 2
  in 2 MON L
  in 3 MON R
  in 4 VIRTUAL 1
  in 5 VIRTUAL 2
  in 6 AUX1 L
  in 7 AUX1 R
  in 8 AUX2 L
  in 9 AUX2 R
  out 0 MON L
  out 1 MON R
  out 2 VIRTUAL 1
  out 3 VIRTUAL 2
  out 4 HP L
  out 5 HP R
```

Nota: l'indice `0` di `--asio-info` è 0-based; nei config del router `channels` sono 0-based; nella UI sono mostrati 1-based. La web app deve esporre etichette 1-based e mantenere la conversione in un solo punto.

Altri driver osservati: `Universal Audio Thunderbolt`, `ReaRoute ASIO (x64)`, `VB-Matrix VASIO-8/64A/64B/128`, `VB-Matrix VAIO` (endpoint Windows).

## 4. Cosa è già pronto

- Inventario canali via `--asio-info <driver>`.
- Inventario endpoint via `--endpoint-info [filtro] --json <file>`.
- Export config da progetto mixer: `NL Audio Mixer.exe --export-engine-config <project.json> <router-config.json>`.
- Creazione progetto remoto: `NL Audio Mixer.exe --create-remote-profile <spec.json> <project.json>`.
- Router headless: `NLMatrixRouter.exe --config <config.json> [--control <file>] [--telemetry <file>] [--log <file>]`.
- Controllo stop: scrivere `stop\n` nel file `--control`; il router sfuma e termina.
- Telemetria: `METERS {...}` con nodi, RMS/peak, stato, device, clock.
- ReaRoute: driver ASIO `ReaRoute ASIO (x64)` e preset `presets/rearoute_4ch_matrix.json`, `presets/rearoute_4ch_mixer.json`.
- VASIO/VAIO: server/bridge nativi in NL Matrix; preset `presets/vbmatrix_vasio8_matrix.json`, `presets/vaio_allinone_matrix.json`.

## 5. Integrazione web consigliata

Non esporre `NLMatrixRouter.exe` direttamente a Internet. Architettura:

```
Browser (voicebridge.nicolalanci.com)
   | HTTPS / WebSocket
   v
Backend VoiceBridge (Node/Next.js/API)  <-->  NLMatrixRouter.exe (processo locale)
   |  - inventario canali (--asio-info)
   |  - genera config JSON per sessione
   |  - avvia/ferma router con --control
   |  - legge telemetria (METERS)
   v
Apollo ASIO / ReaRoute / VB-Cable / endpoint Windows
```

Vedi `WEB_INTEGRATION.md` per API, modello dati e sicurezza.

## 6. Test e verifica

- `NLMatrixRouter.exe --validate --config <config.json>`: valida il config senza aprire l'audio.
- `NLMatrixRouter.exe --asio-info "Universal Audio USB"`: inventario.
- `NLMatrixRouter.exe --config <config.json> --telemetry <file> --control <file>`: sessione reale; verificare `METERS`.
- `NL Audio Mixer.exe --ui-selftest <report.json>`: test GUI/editor; deve dare `verdict: PASS`.
- `NLMatrixUI.exe --selftest`, `--layouttest`, `--mixertest`: test GUI matrice.
- `NLMatrixRouter.exe --endpoint-info` e `--leg-test`: test endpoint/loopback.
- In VM: VASIO/VAIO hanno limiti noti di timing; host verificato.

## 7. Punti aperti / prossimi passi

1. Implementare il backend web (API + WebSocket) e la UI di selezione canali Apollo (vedi `WEB_INTEGRATION.md`).
2. Decidere il modello di sessione: un router per sessione o un router persistente con più config? Consiglio: un `NLMatrixRouter.exe` per sessione utente, avviato dal backend, con file config/telemetria/control isolati.
3. Aggiungere a `NL Audio Mixer`/router un'interfaccia di controllo strutturata (JSON via stdin/stdout o file di comando) per evitare parsing di stdout; oggi si usa `--control` e `--telemetry`.
4. Se serve selezione dinamica dei canali senza riavvio del router, aggiungere un comando di riconfigurazione live; oggi il cambio topologia richiede riavvio.
5. Integrare autenticazione/autorizzazione e isolamento per utente; non esporre file di controllo/telemetria.
6. Test end-to-end con Apollo reale + ReaRoute + browser; test di latenza e clock.
7. Valutare un endpoint HTTP locale (solo loopback) nel router per inventario e stato, con token; oppure mantenere il backend come unico controllore.

## 8. File di riferimento

- `source/mixer_main.cpp` — GUI mixer, `ProjectModel`, `EngineController`, `SourceEditorPanel`, `DestinationEditorPanel`, `RemoteSetupPanel`.
- `source/mixer_remote_setup.h` — wizard sessione remota e `makeRemoteProject`.
- `source/router_main.cpp` — motore completo e CLI.
- `source/matrix_engine.h` — DSP/ring/clock.
- `source/mixer_panel.h` — pannello mixer.
- `source/wasapi_loopback.*`, `source/process_loopback.*` — cattura WASAPI/processo.
- `source/vaio_bridge.*`, `source/vasio_host.*` — driver VB-Audio.
- `source/nl_driver_client.*` — client driver NL legacy (da non usare per la web app).
- `presets/` — profili pronti.
- `samples/` — esempi.
