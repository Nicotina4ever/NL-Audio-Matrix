# ENGINE REFERENCE — comandi, JSON e canali

## 1. Eseguibili

| Eseguibile | Ruolo |
|---|---|
| `NLMatrixRouter.exe` | Motore audio headless; possiede ASIO/WASAPI; legge config JSON; telemetria e controllo file. |
| `NLMatrixUI.exe` | GUI matrice completa (sorgenti, destinazioni, bus, patchbay, mixer). |
| `NL Audio Mixer.exe` | GUI rapida stile mixer; esporta config per il router e lo avvia. |
| `NLMatrixEndpointCheck.exe` | Diagnostica endpoint/render/capture, test toni. |
| `NLMatrixAsioProbe.exe` | Probe ASIO. |

## 2. Inventario

### 2.1 ASIO

```powershell
NLMatrixRouter.exe --asio-info "Universal Audio USB"
```

Output: riga intestazione `driver: inputs=N outputs=M currentRate=... defaultBuffer=... rates=... buffers=...`, poi `in <0-based> <nome>` e `out <0-based> <nome>`.

Per la web app: parsare `in`/`out`; mostrare `<nome>` e numero 1-based; memorizzare l'indice 0-based nel config router.

### 2.2 Endpoint Windows

```powershell
NLMatrixRouter.exe --endpoint-info [filtro] --json endpoints.json
```

Elenca render/capture con canali, rate, bit depth. Usare per popolare l'elenco degli endpoint di invio/ritorno (VB-Cable, ReaRoute, hardware).

### 2.3 ReaRoute

ReaRoute è un driver ASIO opzionale già installato; non richiede driver NL. È selezionabile come driver ASIO (`ReaRoute ASIO (x64)`) e nei preset:

- `presets/rearoute_4ch_matrix.json`
- `presets/rearoute_4ch_mixer.json`

## 3. Config del router (`router-config.json`)

Schema osservato da `EngineController::exportConfig` in `source/mixer_main.cpp`.

```json
{
  "name": "Sessione remota",
  "version": 3,
  "asio": "Universal Audio USB",
  "graphClock": "asio",
  "graphSampleRate": 48000,
  "graphBuffer": 256,
  "engine": { "bufferMode": "safe" },
  "devices": [
    {
      "id": "main",
      "backend": "asio",
      "driver": "Universal Audio USB",
      "sampleRate": 0,
      "buffer": 0,
      "clockMaster": true,
      "rateAuto": true
    }
  ],
  "sources": [
    {
      "id": "src-1",
      "name": "Apollo MIC/LINE/HIZ 1",
      "type": "asio-in",
      "deviceId": "main",
      "channels": [0],
      "gainDb": 0,
      "pan": 0,
      "polarity": false,
      "muted": false,
      "enabled": true
    }
  ],
  "destinations": [
    {
      "id": "dst-1",
      "name": "Invio alla piattaforma",
      "type": "render",
      "endpoint": "CABLE Input (VB-Audio Virtual Cable)",
      "channels": [0, 1],
      "gainDb": 0,
      "muted": false,
      "enabled": true,
      "mixMinus": []
    }
  ],
  "routes": [
    {
      "source": "src-1",
      "destination": "dst-1",
      "gainDb": 0,
      "enabled": true,
      "channelMap": [0]
    }
  ]
}
```

Note:
- `devices[].sampleRate=0` / `buffer=0` con `rateAuto=true` significano “segui la scheda”.
- `graphClock`: `asio` se il master ASIO pilota il grafo; `independent` per clock indipendente (WASAPI/VASIO).
- `sources[].type`: `asio-in`, `capture`, `loopback`, `process`, `bus`, `driver`, `test`, `vasio-in`, `vaio-in`.
- `destinations[].type`: `asio-out`, `render`, `driver`, `vasio-out`, `vaio-out`.
- `routes` sono espliciti; `mixMinus` è l'elenco delle sorgenti escluse da una destinazione.
- `channelMap` può mappare i canali della sorgente sui canali della destinazione.

## 4. Progetto NL Audio Mixer (`project.json`)

Formato salvato dalla GUI (`projectToVar` / `projectFromVar`):

- `name`, `preset` (`quick`, `remote`, `custom`), `asioDrivers`, `independentClock`, `rateAuto`, `bufferAuto`, `sampleRate`, `bufferSize`, `engineMode`, `engineAutostart`
- `sources[]`: `{id,name,type,deviceIndex,firstChannel,numChannels,endpoint,processName,driverEndpoint,gainDb,pan,muted,solo,enabled}`
- `destinations[]`: `{id,name,type,deviceIndex,firstChannel,numChannels,endpoint,driverEndpoint,role,gainDb,muted,solo,enabled,monitor,excludeSourceIds}`
- `routes` derivati dalle destinazioni e da `excludeSourceIds`.

Comandi:

```powershell
NL Audio Mixer.exe --export-engine-config project.json router-config.json
NL Audio Mixer.exe --create-remote-profile spec.json project.json
```

`spec.json` per `--create-remote-profile`:

```json
{
  "inputBackend": "asio",
  "inputDevice": "Universal Audio USB",
  "firstChannel": 0,
  "channelCount": 2,
  "sendRender": "CABLE Input (VB-Audio Virtual Cable)",
  "sendChannels": 2,
  "returnMode": "direct",
  "returnDevice": "",
  "manualFormat": false,
  "sampleRate": 48000,
  "buffer": 256,
  "engineMode": "safe"
}
```

## 5. Esecuzione e controllo del router

```powershell
NLMatrixRouter.exe --config router-config.json --control control.txt --telemetry telemetry.log --log router.log
```

- `--control <file>`: il router polla il file; scrivere `stop` per arresto graceful.
- `--telemetry <file>`: righe `METERS {json}`; l'ultima riga contiene nodi, `engineHealthy`, `engineState`, `rate`, `buffer`, `devices`, ecc.
- `--seconds N`: auto-stop per test.
- `--validate`: valida il config senza avviare.
- Per una sessione web: un processo router per sessione, con file in una directory dedicata; terminare con `stop` e fallback a kill solo dopo timeout.

## 6. VASIO / VAIO

- VASIO: `vaio`? No: `VASIO` è in `source/vasio_host.*`; il router fa da server shared memory; varianti 8/64A/64B/128; UI seleziona canali attivi.
- VAIO: `vaio-in`/`vaio-out` vengono espansi in `capture` su `VBMatrix Out N` + `render` su `VBMatrix In N` + enabler `__vaio_enable_in/out_N`; fallback automatico a `CABLE Input` se il canale non è disponibile.
- Per la web app non servono dettagli VAIO/VASIO: usare ASIO/ReaRoute/WASAPI; VASIO/VAIO sono opzionali.
