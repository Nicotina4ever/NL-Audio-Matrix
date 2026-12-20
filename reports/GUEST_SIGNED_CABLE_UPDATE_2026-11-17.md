# Aggiornamento VB-CABLE firmato: procedura guest VMware

Script: `tools/vm/Update-GuestSignedCable.ps1`, Windows PowerShell 5.1 compatibile. Preparato senza eseguire operazioni nel guest. Root orchestra snapshot, trasferimento, privilegi e riavvii. Lo script rifiuta un computer non VMware o un nome diverso prima di creare directory o invocare strumenti driver.

Il coordinatore ha rilevato successivamente che il guest `TESTNLMATRIX` usa già PnP **3.3.1.7**, `oem13.inf`, immagine Win10 nel Driver Store, TESTSIGNING No e processo amministratore. Per questo guest la scelta iniziale è **Inspect / Verify**, senza aggiornare un driver già corretto. Il risultato deve comunque confermare hash, firma, problem code e servizio.

Snapshot riferito dal coordinatore: `NL-pre-signed-cable-20261117`.

## Invocazione nel guest

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File C:\NLMatrix\Update-GuestSignedCable.ps1 -Phase Inspect -ExpectedComputerName TESTNLMATRIX -WorkDirectory C:\NLMatrix\SignedCableUpdate
powershell.exe -NoProfile -ExecutionPolicy Bypass -File C:\NLMatrix\Update-GuestSignedCable.ps1 -Phase Verify -ExpectedComputerName TESTNLMATRIX -WorkDirectory C:\NLMatrix\SignedCableUpdate
```

Nessun nome di macchina host è consentito. `PackageDirectory` non serve per rilevare che il driver moderno è già presente. Se fornita, la cartella sorgente viene verificata senza modificarla.

Esiti rilevanti: `ALREADY_TARGET`, `TARGET_VERIFIED`, `TARGET_NOT_BOUND`, `REBOOT_NOT_YET_OBSERVED`. `TARGET_VERIFIED` verifica binding PnP, servizio running, file associato con hash atteso e Authenticode Valid, problem code 0. Non legge l'immagine kernel residente in memoria; dopo una vera sostituzione richiede evidenza di un boot differente dal boot memorizzato prima dell'update.

Risultati: `C:\NLMatrix\SignedCableUpdate\latest-summary.json` e sottocartella con `before.json`, BCD prima/dopo, comandi/log e `summary.json`.

## Sorgenti e layout

Il pacchetto Win10 è fissato agli hash già osservati:

| File | SHA-256 |
| --- | --- |
| `vbMmeCable64_win10.inf` | `61c857be74831cc299d9be62f8d49d137f14063454fc54f859d5bc9b4b813daf` |
| `vbaudio_cable64_win10.sys` | `f01344602472f1b527de5ee98f18987c03db48fea444e457d061e937f1d531d5` |
| `vbaudio_cable64_win10.cat` | `0a921ebadbe39cf3fa7c14ff37d1ca22565a9651244bd3ac177dc810bc99072e` |

SYS e CAT devono risultare Authenticode Valid nel guest. L'INF rimane identico, verificato tramite hash e catalogo Windows durante staging. `SourceDisksFiles` assegna i file al **disk ID 222**: non significa che occorra una sottocartella `222`. Nel pacchetto originale i SYS sono accanto all'INF e alla CAT; conservare il pacchetto completo, incluso ARM64, evita assunzioni sull'inventario.

## Update soltanto se necessario

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File C:\NLMatrix\Update-GuestSignedCable.ps1 -Phase Update -ExpectedComputerName TESTNLMATRIX -PackageDirectory C:\NLMatrix\VBCABLE_Driver_Pack45 -WorkDirectory C:\NLMatrix\SignedCableUpdate -SnapshotName NL-pre-signed-cable-20261117 -DevConPath C:\NLMatrix\devcon.exe
```

La fase Update richiede elevazione e nome dello snapshot comunicato dall'orchestratore. Lo script non può verificare uno snapshot VMware dall'interno del guest e non ne pretende l'esistenza senza l'orchestratore.

Se già corrispondente: `ALREADY_TARGET`, nessuna reinstallazione. Altrimenti:

1. Richiede esattamente un nodo presente con hardware ID `VBAudioVACWDM` e un binding OEM identificabile.
2. Esporta l'OEM installato con `pnputil /export-driver`, conserva INF/file/hash e stato originale nel manifest prima di mutare driver.
3. Esporta una copia del BCD e memorizza enum corrente/completo. Non modifica boot policy, TESTSIGNING, certificati, Secure Boot o default audio.
4. Usa `pnputil /add-driver <INF> /install`, senza reboot automatico.
5. Rileva il binding effettivo: se Windows non seleziona il nuovo INF, impiega `devcon update <INF> VBAudioVACWDM`, solo nel guest e soltanto se fornito il DevCon SDK con hash fissato `282ff232c35fcb82dad2fdae56c775523409494b175a5a83d7441b5fa65cb3f9`.
6. Restituisce `REBOOT_REQUIRED`; il coordinatore riavvia il guest e richiama Verify. Confronta BCD prima/dopo l'operazione.

PnPUtil non forza un driver classificato peggio; DevCon Update forza il driver dell'INF specificato sul relativo hardware ID. Questa distinzione è documentata da Microsoft: [PnPUtil command syntax](https://learn.microsoft.com/en-us/windows-hardware/drivers/devtest/pnputil-command-syntax), [DevCon Update](https://learn.microsoft.com/en-us/windows-hardware/drivers/devtest/devcon-update).

Il percorso ufficiale VB richiede estrazione locale completa, setup amministratore e riavvio dopo installazione o rimozione. Il setup propone la rimozione quando il prodotto è già installato. Non è stata trovata nel manuale una sintassi silent `/S` verificata per questo eseguibile; non viene inventata né usata. Fonte: [VB-CABLE Reference Manual, ottobre 2024, pagine 4–5](https://vb-audio.com/Cable/VBCABLE_ReferenceManual.pdf). La procedura PnP diretta è una scelta di test esplicita per il guest, con verifica del binding successiva, non un'affermazione che il fornitore la documenti come proprio aggiornamento ufficiale.

## Rollback

Il ripristino dello snapshot resta la via completa posseduta dal coordinatore. Lo script offre anche `-Phase Rollback` con stesso WorkDirectory/ManifestPath, SnapshotName e DevConPath: ricontrolla tutti gli hash del pacchetto esportato, lo ristaggia e forza il binding originale con DevCon. Non elimina alla cieca OEM package e non riavvia automaticamente; restituisce `ROLLBACK_REBOOT_REQUIRED`. Dopo rollback a una versione legacy, Verify del target moderno deve naturalmente fallire: confrontare invece lo stato originale e il backup, oppure ripristinare lo snapshot.

## Verifica locale dello script

Parser PowerShell: PASS. Eseguito il solo guard test sull'host tramite `powershell.exe` 5.1 in modalità Inspect, nome atteso `TESTNLMATRIX`: exit 1, messaggio di rifiuto previsto, directory test non creata. Nessun comando driver raggiunto. Log: `reports/rea-vbcable-20261117/guest-script-host-guard.log`.

SHA-256 script alla consegna: `43408c3dcd66e3a7fbc4e381acbe5e41e8de46bd1ae3027ec52289d570429751`. Le fasi Update/Rollback non sono state eseguite da questo worker. I risultati guest effettivi vanno aggiunti dall'orchestratore dopo l'esecuzione.
