# VB-Audio: verifica statica dei driver locali

Data: 2026-11-17 (Europe/Rome). Analisi richiesta esplicitamente dall'utente tramite `reverse-engineer-anything`. Nessun driver o installer avviato, nessuna installazione, nessuna modifica ai riferimenti o alle impostazioni audio. Questa verifica riguarda il pacchetto locale, non la versione corrente pubblicata dal fornitore.

Aggiornamento successivo: il driver VB-CABLE già installato è stato provato con due stream WASAPI espliciti, senza installare/eseguire i file del pacchetto analizzato. Risultati e distinzione tra evidenze statiche del pacchetto e osservazioni runtime del dispositivo installato in [ENDPOINT_PAIR_CHECK_2026-11-17.md](ENDPOINT_PAIR_CHECK_2026-11-17.md). Le frasi "non verificato" sotto descrivono l'ambito della sola analisi statica iniziale.

**Identità runtime chiarita successivamente:** il servizio host carica la variante legacy `vbaudio_cable64_win7.sys`, PnP versione **1.0.3.5 del 2014**, non il nuovo `vbaudio_cable64_win10.sys` versione 3.3.1.7 analizzato sotto. Il driver host ha mostrato salti di fase nelle verifiche strict successive; nessun test audio della variante Win10 moderna è stato eseguito. Dettagli e limiti di attribuzione in [SIGNED_ENDPOINT_ROUTE_2026-11-17.md](SIGNED_ENDPOINT_ROUTE_2026-11-17.md).

## Risultato pratico

Il pacchetto contiene un vero driver audio Windows kernel, non una libreria audio da incorporare nell'eseguibile NL. La via immediata è usare, quando già installati, i suoi endpoint come dispositivi WASAPI generici: il router NL invia il mix al render scelto dall'utente e la piattaforma remota apre il capture corrispondente. Non occorre avviare OBS per questo percorso. Il pacchetto analizzato non offre una API esportata con cui sostituire il backend NL o il trasporto del driver proprietario.

L'assenza di dipendenze user-mode nelle importazioni e l'INF sono compatibili con un funzionamento del driver indipendente dall'interfaccia grafica VB-CABLE. Questa è una deduzione statica: l'avvio e la continuità audio senza pannello VB non sono stati provati in questa sessione.

Cambiare codice, stringhe o risorse firmate del `.sys` cambia i byte autenticati; modificare l'INF cambia i dati del pacchetto coperti dal catalogo. Non è un metodo per ottenere un nuovo driver NL con la firma originale. La sola rinomina del file non implica necessariamente l'invalidazione della firma incorporata, ma non aggiorna l'INF, il catalogo, gli identificatori, i reference string KS o il codice del driver e non crea nuovi endpoint NL. Nessun aggiramento dei controlli di caricamento è stato implementato.

## Identità degli artefatti osservati

Directory: `references/third_party/VB-Audio/VBCABLE_Driver_Pack45/VBCABLE_Driver_Pack45/`.

| File | Byte | SHA-256 |
| --- | ---: | --- |
| `vbaudio_cable64_win10.sys` | 140760 | `f01344602472f1b527de5ee98f18987c03db48fea444e457d061e937f1d531d5` |
| `vbMmeCable64_win10.inf` | 11361 | `61c857be74831cc299d9be62f8d49d137f14063454fc54f859d5bc9b4b813daf` |
| `vbaudio_cable64_win10.cat` | 12862 | `0a921ebadbe39cf3fa7c14ff37d1ca22565a9651244bd3ac177dc810bc99072e` |
| `VBCABLE_ControlPanel.exe` | 930048 | `f5b44706fe7ba2eed0516dee791f826dc7a9891e997f6ce9704e2899300b14ff` |
| `VBCABLE_Setup_x64.exe` | 937728 | `734c35dfa6d98f48782a451633ceb471166ec70d60482fd89a1123d0ee3c4f41` |
| `readme.txt` | 3846 | `f865f3e78e37006d48e56c93f51eff4ca79acda9969854400d79bfa3db38a8d5` |

Hash rilevati con PowerShell e, per il driver principale, confermati da REA. La directory contiene anche driver x86 precedenti, x64 precedenti e ARM64; non sono stati decompilati né confrontati funzionalmente.

## Evidenze REA conservate

REA CLI disponibile: `6.9.0`. Gli strumenti MCP REA non erano esposti nella sessione; sono stati usati i parser statici della CLI esistente senza riparare registrazioni o installare altri motori.

| Evidenza | File locale | Osservazione |
| --- | --- | --- |
| `ev_f4307bbca8d495fcfb86ca9dd1c7c753c4c4343975cf7be458d436fc1de51176` | `rea-vbcable-20261117/imports.json` | PE32+, AMD64, 44 importazioni, 4 moduli, nessuna delay import |
| `ev_03798eea4e0b25bc0a5f8582deab9719fe82c68723ad73f7220447043dae40bc` | `rea-vbcable-20261117/exports.json` | Nessuna directory export; zero export per nome o ordinale |
| Errore, nessuna Evidence completa prodotta | `rea-vbcable-20261117/certificates.json` | Decoder PKCS#7 REA: nesting ASN.1 oltre il limite fisso di 32; richiesta non ripetuta |
| Stato provider CLI, non Evidence di esecuzione del driver | `rea-vbcable-20261117/providers.json` | Ghidra, IDA e Kuna non configurati; Hopper non supportato sull'host Windows |

Importazioni osservate:

- `portcls.sys` (9): registrazione subdevice e connessioni, creazione port/miniport, inizializzazione adapter, dispatch IRP, gestione alimentazione.
- `ntoskrnl.exe` (29): pool kernel, device interface, registro, spinlock, eventi e timer.
- `HAL.dll` (1): `KeQueryPerformanceCounter`.
- `WDFLDR.SYS` (5): binding/versioni WDF.

Queste tabelle non descrivono tutte le chiamate indirette, la raggiungibilità delle funzioni o un protocollo IOCTL privato. Il fatto che non ci siano export non esclude proprietà KS o IOCTL: questi restano non ricostruiti.

## INF e formati

Lettura diretta di `vbMmeCable64_win10.inf`:

- Righe 10-11: `DriverVer = 10/07/2024,3.3.1.7`, catalogo `vbaudio_cable64_win10.cat`.
- Righe 168/178: interfacce render e capture; duplicazione corrispondente per ARM64 alle righe 194/204.
- Righe 215-216: default OEM WAVEFORMATEXTENSIBLE PCM, 48000 Hz, 2 canali, 24 bit, block align 6, 288000 byte/s, mask stereo 3.
- Righe 229/241: servizio kernel demand-start dal Driver Store, separato per AMD64 e ARM64.
- Riga 251: KMDF `1.15`.
- Righe 263-264: hardware ID `VBAudioVACWDM`, servizio `VBAudioVACMME`.
- Righe 313-316: nomi `VB-Audio Point`, `CABLE Output`, `CABLE Input`, `CABLE In 16 Ch`.

Il `readme.txt` dichiara fino a 16 canali per Windows 10 x64 dal 2024. Il default stereo dell'INF non è un limite universale del driver. Nessuna enumerazione o apertura audio è stata svolta qui: capacità effettive, formati negoziati e mappa canali devono provenire dal backend sul dispositivo installato. Il codice NL deve conservare il numero di canali rilevato, senza assumere stereo o identificare un prodotto dal nome.

## Firma: verifica shell separata da REA

`Get-AuthenticodeSignature` restituisce `Valid` per `.sys`, `.cat`, pannello e setup x64. Per il driver: firmatario `BUREL VINCENT Entrepreneur individuel`, thumbprint `A77952D93229D0EC36E2543081EEA7D125732B9C`. Dati in `rea-vbcable-20261117/shell-authenticode.json` e `shell-artifact-identities.json`.

La validità riportata da Authenticode non dimostra il caricamento del driver sotto le specifiche policy kernel/Secure Boot/HVCI del PC o la corrispondenza completa di tutti i membri del catalogo. Non è stato tentato alcun caricamento. `UnknownError` su `.inf` e `.txt` nella raccolta generica non significa che il pacchetto non sia catalog-signed: quei file non sono PE con firma incorporata.

## Scelte implementabili

1. **Uso quotidiano immediato:** mantenere il driver già installato intatto, selezionare endpoint per ID persistente e canali enumerati, instradare il mix NL via WASAPI. Conservare opzionale questo backend. Nessun pannello VB o OBS richiesto dall'architettura proposta; da convalidare con un client remoto reale.
2. **Endpoint con identità NL:** continuare il driver SysVAD già presente nel progetto, trasporto e test solo in VM/secondo PC. Il driver VB non dà una scorciatoia che trasferisca la firma a un binario ricostruito.
3. **Ricostruzione interna del driver VB:** non completata. Servono un provider nativo già disponibile/configurato e una domanda mirata (formati KS, timer/ring o property set) prima di una decompilazione utile. La sola tabella import non fornisce codice audio riutilizzabile o un equivalente funzionante.

Checklist richiesta: identità e import/export **risposte**; INF/default e nomi **risposti**; caricamento/audio/16 canali **non verificati**; IOCTL/memoria condivisa privata **non ricostruiti**; riuso come endpoint Windows **percorso praticabile da testare**; nuovo driver NL derivato e funzionante **non realizzato da questa analisi**.

## Ripetibilità

Da PowerShell nella radice del progetto:

```powershell
$vbDriver = Join-Path (Get-Location) 'references/third_party/VB-Audio/VBCABLE_Driver_Pack45/VBCABLE_Driver_Pack45/vbaudio_cable64_win10.sys'
Get-FileHash -LiteralPath $vbDriver -Algorithm SHA256
Get-AuthenticodeSignature -LiteralPath $vbDriver
rea inspect-pe-imports $vbDriver --format json --full-output
rea inspect-native-exports $vbDriver --format json --full-output
```

I parser sono operazioni statiche, non eseguono il driver. La CLI one-shot termina il proprio stato a ogni comando; nessuna sessione nativa è stata aperta e nessun motore da chiudere rimane attivo. Le risposte complete sono salvate localmente nei file indicati.
