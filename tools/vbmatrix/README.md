# Driver VB-Audio — setup per NL Matrix

`vbmatrix-setup.ps1` scarica dal sito VB-Audio i setup ufficiali di **VB-Matrix** (driver VASIO/VAIO) e **VB-Cable**, ne verifica la firma Authenticode e li esegue separatamente. Non ridistribuisce binari VB-Audio.

NL Matrix ospita direttamente il driver **VASIO** (shared memory `VBVASIOClientV2{...}`) e usa gli endpoint **VAIO** come normali dispositivi Windows: non serve avviare VB-Matrix, la sua GUI o un motore esterno. Il vecchio helper del motore VB-Matrix è stato rimosso.

## Uso

Da NL Matrix: **Strumenti → Installa driver VB-Audio (VB-Matrix e VB-Cable)...**

Oppure:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\vbmatrix-setup.ps1 -DryRun
powershell -NoProfile -ExecutionPolicy Bypass -File .\vbmatrix-setup.ps1
```

Opzioni: `-DryRun`, `-SkipCable`, `-SkipMatrix`, `-NoRebootPrompt`, `-Force`.

## Requisiti

- Windows 10/11, PowerShell 5.1, account amministratore e riavvio per l'installazione.
- **NL Matrix va avviato come utente normale (non Amministratore)**: con processo elevato il driver ASIO VASIO non si apre (verificato in VM).
- I driver VASIO/VAIO sono prodotti VB-Audio donationware: installazione ufficiale, nessuna modifica ai binari.
