# WEB INTEGRATION — esporre i canali Apollo su voicebridge.nicolalanci.com

## 1. Modello

```
Browser web  --HTTPS/WebSocket-->  Backend VoiceBridge  --process/files-->  NLMatrixRouter.exe  --ASIO/WASAPI-->  Apollo / ReaRoute / VB-Cable
```

Il browser non apre ASIO e non lancia eseguibili. Il backend (Node/Next.js, Python, .NET) gira sulla macchina Windows che ha la Apollo e gestisce:

- inventario driver/canali (`--asio-info`, `--endpoint-info`);
- creazione e salvataggio di una `Session` (config router + metadati);
- avvio/arresto di `NLMatrixRouter.exe` con file dedicati;
- lettura telemetria e push via WebSocket/SSE;
- autenticazione e autorizzazione.

## 2. Modello dati consigliato

```ts
type ApolloChannel = {
  id: string;          // "in:0", "out:2"
  direction: "in" | "out";
  index: number;       // 0-based come --asio-info
  label: string;       // "MIC/LINE/HIZ 1"
  displayNumber: number; // 1-based per la UI
  driver: string;      // "Universal Audio USB"
};

type SessionChannel = {
  sourceId: string;    // es. "src-mic1"
  apolloChannel: string; // "in:0"
  destinationId: string; // es. "send-cable"
  destinationChannel: number; // 0-based
  gainDb: number;
  pan: number;
  muted: boolean;
};

type Session = {
  id: string;
  name: string;
  driver: string;      // "Universal Audio USB"
  sendEndpoint: string; // es. "CABLE Input (VB-Audio Virtual Cable)"
  returnMode: "direct" | "process" | "capture";
  returnDevice?: string;
  sampleRate: number | null; // null = follow interface
  buffer: number | null;
  channels: SessionChannel[];
};
```

## 3. API proposta

### `GET /api/audio/devices`
Restituisce driver ASIO disponibili e endpoint WASAPI (dal backend, cache 30 s).

### `GET /api/audio/apollo/channels?driver=Universal%20Audio%20USB`
Restituisce `ApolloChannel[]`; il backend esegue `NLMatrixRouter.exe --asio-info <driver>` e converte `in/out` in JSON. Esempio:

```json
{
  "driver": "Universal Audio USB",
  "inputs": [
    {"index": 0, "label": "MIC/LINE/HIZ 1", "displayNumber": 1},
    {"index": 1, "label": "MIC/LINE 2", "displayNumber": 2}
  ],
  "outputs": [
    {"index": 0, "label": "MON L", "displayNumber": 1},
    {"index": 1, "label": "MON R", "displayNumber": 2}
  ]
}
```

### `POST /api/sessions`
Body: `Session` (senza id). Il backend:
1. valida i canali contro `--asio-info`;
2. costruisce `router-config.json` (vedi `ENGINE_REFERENCE.md`);
3. valida con `NLMatrixRouter.exe --validate`;
4. salva in `sessions/<id>/router-config.json`;
5. opzionalmente avvia il router.

### `POST /api/sessions/{id}/start` / `stop`
Start: lancia `NLMatrixRouter.exe --config ... --control control.txt --telemetry telemetry.log --log router.log` in background.
Stop: scrive `stop` in `control.txt`; attende exit; fallback kill dopo 3 s.

### `GET /api/sessions/{id}/state` e `WS /ws/sessions/{id}`
Restituisce/streama: `{state, engineHealthy, rate, buffer, nodes:[{id,name,kind,rmsL,rmsR,online}]}` leggendo l'ultima riga `METERS` del file telemetria.

## 4. Generazione config: esempio Apollo → CABLE

Per esporre il canale 1 Apollo (indice 0) su CABLE Input canale 1 (indice 0) e il canale 2 Apollo (indice 1) su CABLE Input canale 2 (indice 1):

```json
{
  "name": "VoiceBridge — Apollo 1/2 → CABLE",
  "version": 3,
  "asio": "Universal Audio USB",
  "graphClock": "asio",
  "graphSampleRate": 48000,
  "graphBuffer": 256,
  "engine": { "bufferMode": "safe" },
  "devices": [{ "id": "main", "backend": "asio", "driver": "Universal Audio USB", "sampleRate": 0, "buffer": 0, "clockMaster": true, "rateAuto": true }],
  "sources": [
    { "id": "src-1", "name": "Apollo MIC/LINE/HIZ 1", "type": "asio-in", "deviceId": "main", "channels": [0], "gainDb": 0, "pan": 0, "polarity": false, "muted": false, "enabled": true },
    { "id": "src-2", "name": "Apollo MIC/LINE 2", "type": "asio-in", "deviceId": "main", "channels": [1], "gainDb": 0, "pan": 0, "polarity": false, "muted": false, "enabled": true }
  ],
  "destinations": [
    { "id": "dst-1", "name": "Invio CABLE", "type": "render", "endpoint": "CABLE Input (VB-Audio Virtual Cable)", "channels": [0, 1], "gainDb": 0, "muted": false, "enabled": true, "mixMinus": [] }
  ],
  "routes": [
    { "source": "src-1", "destination": "dst-1", "gainDb": 0, "enabled": true, "channelMap": [0] },
    { "source": "src-2", "destination": "dst-1", "gainDb": 0, "enabled": true, "channelMap": [1] }
  ]
}
```

Nota: `channelMap` di una sorgente mono su destinazione stereo: `[0]` mappa sul primo canale; verificare il comportamento del router per il canale 2 (usare due destinazioni mono o una sorgente stereo se il router non accetta map parziali). Per la UI web conviene esporre **una destinazione per coppia/canale** o usare `channelMap` esplicito.

## 5. ReaRoute

ReaRoute è un driver ASIO opzionale. Per esporre i canali Apollo a REAPER o a una pipeline già basata su ReaRoute:

- usare `driver: "ReaRoute ASIO (x64)"` come master (oppure `Universal Audio USB` come master e ReaRoute come device ASIO aggiuntivo);
- i preset `presets/rearoute_4ch_matrix.json` / `rearoute_4ch_mixer.json` mostrano la topologia 4 canali;
- il backend web può generare lo stesso schema con i canali Apollo scelti;
- non serve il driver NL.

## 6. Sicurezza e operatività

- Backend autenticato; mai esporre `control.txt`/`telemetry.log` o l'eseguibile al browser.
- Un processo router per sessione; directory `sessions/<id>/`; lock per evitare doppio avvio.
- Timeout di avvio/stop; log rotati; pulizia processi orfani.
- Rate/buffer: usare `0`/`null` per “segui la scheda”; non forzare 48 kHz se Apollo/Console usa altro.
- Testare con Apollo reale + ReaRoute + CABLE; verificare che REAPER/UAD Console restino sovrani.

## 7. Prossimi passi per l'agente web

1. Implementare `GET /api/audio/apollo/channels` e la UI di selezione (checkbox per canale, etichette 1-based).
2. Implementare `POST /api/sessions` + generatore config (partire dall'esempio e da `source/mixer_main.cpp::EngineController::exportConfig`).
3. Implementare start/stop + WebSocket meter.
4. Testare in locale con `NLMatrixRouter.exe --validate` e una sessione reale.
5. Aggiungere login/ruoli e limiti di sessione.
