# VB-Matrix / VB-Cable — integrazione NL Matrix

Script di supporto per usare il motore ufficiale VB-Audio Matrix (preferibilmente Coconut, 8 VAIO) in background, con avvio/arresto/riavvio da NL Matrix e installazione guidata dei pacchetti ufficiali VB-Audio.

## File

- `vbmatrix-engine.ps1` — azioni: `status`, `start`, `stop`, `restart`, `configure`; opzioni `-Slots N`, `-Quiet`.
- `vbmatrix-setup.ps1` — rileva/installa VB-Cable e VB-Matrix Coconut dai setup ufficiali; opzioni `-DryRun`, `-SkipCable`, `-SkipMatrix`, `-NoRebootPrompt`, `-Force`.
- `vbmatrix-quick-setup.ps1` — eseguito una volta al logon dopo il riavvio; avvia il motore e rimuove il RunOnce.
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

1. Il motore non è un binario separato: è dentro `VBAudioMatrix_x64.exe` / `VBAudioMatrixCoconut_x64.exe`. Lo script avvia l'app ufficiale, chiude la finestra About/Registration, nasconde la finestra principale e la lascia girare in background.
2. `vbmatrix-engine.ps1` salva la configurazione utente (`Documents\VBAudioMatrix` ed eventuale `VBAudioMatrixCoconut`) e il registro, genera `%LOCALAPPDATA%\NL Audio Matrix\VBMatrix\engine.xml` con gli slot VAIO in loopback (8 per Coconut), avvia l'app con `-l"engine.xml"` e ripristina tutto allo `stop`.
3. `vbmatrix-setup.ps1` scarica dal sito VB-Audio i pacchetti ufficiali, verifica la firma Authenticode, esegue i setup ufficiali separatamente e imposta il RunOnce per il quick setup. Non ridistribuisce binari VB-Audio.
4. `vbmatrix-quick-setup.ps1` al primo accesso avvia il motore una volta; poi NL Matrix può avviarlo/arrestarlo/riavviarlo.

## Requisiti e limiti

- Windows 10/11 con PowerShell 5.1; per l'installazione serve un account amministratore e un riavvio.
- VB-Matrix Coconut 2.0.3.0 (setup ufficiale) per 8 coppie VAIO; l'app standard usa 4 VAIO. Sul PC di sviluppo è installata la 1.0.2.6 standard: il test 8 coppie è da fare dopo l'installazione di Coconut.
- Il motore ufficiale mostra la finestra About/Registration se non registrato/valutazione; lo script la chiude senza modificare licenze. Per usare Coconut senza promemoria, seguire la licenza/donazione VB-Audio.
- I nomi endpoint usati dai preset sono `VBMatrix In/Out n (VB-Audio Matrix VAIO)` e `Analogue 1 + 2 (2- Focusrite USB Audio)`; se rinominati o cambiati, aggiornare i preset.
- EULA VB-Audio: il setup può essere diffuso così com'è con accredito; l'integrazione in un'altra procedura di installazione richiede permesso VB-Audio. Questo helper scarica ed esegue il setup ufficiale separatamente, senza incorporarlo nel pacchetto NL.

## Fonti ufficiali

- VB-Cable: https://vb-audio.com/Cable/ — `VBCABLE_Driver_Pack46.zip`
- VB-Matrix: https://vb-audio.com/Matrix/ — `VBAudioMatrix_Setup_v1030.zip` (standard)
- VB-Matrix Coconut: https://vb-audio.com/Matrix/coconut.htm — `VBAudioMatrix_Setup_v2030.zip`
