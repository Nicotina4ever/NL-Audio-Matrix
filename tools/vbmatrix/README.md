# VB-Matrix / VB-Cable — integrazione NL Matrix

Script di supporto per usare il motore ufficiale VB-Audio Matrix (preferibilmente Coconut, 8 VAIO) in background, con avvio/arresto/riavvio da NL Matrix e installazione guidata dei pacchetti ufficiali VB-Audio.

## File

- `vbmatrix-engine.ps1` — azioni: `status`, `start`, `stop`, `restart`, `configure`; opzioni `-Quiet`. Configura il motore VB-Matrix standard con VASIO-8 online + VAIO1..4 online e bridge bidirezionale; avvia l'exe con `-h` e, sulla versione standard 1.0.2.6 x64, salta in memoria il dialogo About/Registration (headless, nessuna finestra); fallback: clic su "Still Evaluating".
- `vbmatrix-setup.ps1` — rileva/installa VB-Cable e VB-Matrix Coconut dai setup ufficiali; opzioni `-DryRun`, `-SkipCable`, `-SkipMatrix`, `-NoRebootPrompt`, `-Force`.
- `vbmatrix-quick-setup.ps1` — eseguito una volta al logon dopo il riavvio; avvia il motore e rimuove il RunOnce.
- `vbmatrix-engine-template.xml` — configurazione di base con VASIO-8 online, VAIO1..4 online e bridge bidirezionale VASIO-8 ↔ VAIO1..4, usata se non esiste una configurazione utente.
- `README.md` — questo file.

## Uso da NL Matrix

Menu **Strumenti**:
- `Installa / configura VB-Matrix e VB-Cable...` → esegue `vbmatrix-setup.ps1` (UAC);
- `Avvia motore VB-Matrix` → `vbmatrix-engine.ps1 start`;
- `Arresta motore VB-Matrix` → `vbmatrix-engine.ps1 stop`;
- `Riavvia motore VB-Matrix` → `vbmatrix-engine.ps1 restart`;
- `Stato motore VB-Matrix` → `vbmatrix-engine.ps1 status`.

Gli script devono stare accanto a `NLMatrixUI.exe` (installer e portable li copiano).

## Uso manuale

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\vbmatrix-engine.ps1 status
powershell -NoProfile -ExecutionPolicy Bypass -File .\vbmatrix-engine.ps1 start
powershell -NoProfile -ExecutionPolicy Bypass -File .\vbmatrix-engine.ps1 stop
powershell -NoProfile -ExecutionPolicy Bypass -File .\vbmatrix-setup.ps1 -DryRun
```

## Come funziona

1. Il motore non è un binario separato: è dentro `VBAudioMatrix_x64.exe` / `VBAudioMatrixCoconut_x64.exe`. Lo script avvia l'app ufficiale in background; sulla Matrix standard 1.0.2.6 x64 usa `-h` (finestra principale nascosta) e una patch runtime di 5 byte che salta il dialogo About/Registration all'avvio: il motore parte senza GUI. Su versioni diverse fa fallback chiudendo About con "Still Evaluating" e nascondendo la finestra.
2. `vbmatrix-engine.ps1` salva la configurazione utente (`Documents\VBAudioMatrix`) e il registro, genera `%LOCALAPPDATA%\NL Audio Matrix\VBMatrix\engine.xml` con **VASIO8 online + VAIO1..4 online** e bridge bidirezionale VASIO8 ↔ VAIO1..4 (8 canali), avvia l'app con `-h -l"engine.xml"`, applica la patch headless (solo se hash SHA-256 = Matrix standard 1.0.2.6 x64), avvia il motore senza finestra e ripristina tutto allo `stop`.
3. `vbmatrix-setup.ps1` scarica dal sito VB-Audio i pacchetti ufficiali, verifica la firma Authenticode, esegue i setup ufficiali separatamente e imposta il RunOnce per il quick setup. Non ridistribuisce binari VB-Audio.
4. `vbmatrix-quick-setup.ps1` al primo accesso avvia il motore una volta; poi NL Matrix può avviarlo/arrestarlo/riavviarlo.

## Requisiti e limiti

- Windows 10/11 con PowerShell 5.1; per l'installazione serve un account amministratore e un riavvio.
- **Avviare NL Matrix come utente normale (non Amministratore)**: con processo elevato il driver ASIO VASIO-8 risponde `Device didn't start correctly` (verificato in VM); il quick setup da RunOnce gira già come utente normale.
- La Matrix standard 1.0.2.6 (4 VAIO) è sufficiente: VASIO-8 fornisce 8 canali ASIO e il motore lo collega alle 4 VAIO (VBMatrix In/Out 1..4). NL Matrix apre `VB-Matrix VASIO-8` (8 in/8 out, 48 kHz/512); le app Windows usano le 4 coppie VAIO. Verificato in entrambe le direzioni. Coconut/8 VAIO non è richiesto. Se servono più di 8 canali, usare VASIO-64A/B o VASIO-128.
- Il motore ufficiale mostra la finestra About/Registration se non registrato/valutazione. Sulla Matrix standard 1.0.2.6 x64 l'helper salta il dialogo **solo in memoria** (nessuna modifica al file su disco) per uso locale; il processo VB-Matrix resta comunque in background perché contiene il motore. Per distribuire NL Matrix con VB-Matrix integrato o senza dialogo serve l'autorizzazione di VB-Audio: non ridistribuire binari VB-Audio modificati. Dettagli e offset della patch: `reports/vbmatrix-engine/README.md`.
- I preset `vbmatrix_vasio8_*` usano il driver ASIO `VB-Matrix VASIO-8`; i preset `nl_endpoints_*` usano gli endpoint NL e il mic Focusrite. Se i nomi cambiano, aggiornare i preset.
- EULA VB-Audio: il setup può essere diffuso così com'è con accredito; l'integrazione in un'altra procedura di installazione richiede permesso VB-Audio. Questo helper scarica ed esegue il setup ufficiale separatamente, senza incorporarlo nel pacchetto NL.

## Fonti ufficiali

- VB-Cable: https://vb-audio.com/Cable/ — `VBCABLE_Driver_Pack46.zip`
- VB-Matrix: https://vb-audio.com/Matrix/ — `VBAudioMatrix_Setup_v1030.zip` (standard)
- VB-Matrix Coconut: https://vb-audio.com/Matrix/coconut.htm — `VBAudioMatrix_Setup_v2030.zip`
