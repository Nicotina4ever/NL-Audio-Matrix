#requires -Version 5.1
[CmdletBinding()]
param(
    [string]$SourceInf = '',
    [string]$ServiceName = 'VBAudioVACMME',
    [string]$OutputDir = ''
)
$ErrorActionPreference = 'Stop'
$workspace = Split-Path -Parent $PSScriptRoot
if (-not $SourceInf) { $SourceInf = Join-Path $workspace 'references\third_party\VB-Audio\VBCABLE_Driver_Pack45\VBCABLE_Driver_Pack45\vbMmeCable64_win10.inf' }
if (-not $OutputDir) { $OutputDir = Join-Path $workspace ('reports\virtual-driver-update\' + (Get-Date -Format 'yyyyMMdd-HHmmss')) }
$SourceInf = (Resolve-Path -LiteralPath $SourceInf).Path
New-Item -ItemType Directory -Path $OutputDir -Force | Out-Null
$service = Get-CimInstance Win32_SystemDriver | Where-Object Name -eq $ServiceName
if (-not $service) { throw 'Requested installed driver service not found' }
$installedPath = $service.PathName.Trim('"') -replace '^\\SystemRoot', $env:windir
$installedFile = Get-Item -LiteralPath $installedPath
$instances = @(Get-CimInstance Win32_PnPSignedDriver | Where-Object { $_.DeviceName -eq 'VB-Audio Virtual Cable' })
$infText = Get-Content -LiteralPath $SourceInf -Raw
$version = [regex]::Match($infText, '(?m)^DriverVer\s*=\s*(.+)$').Groups[1].Value.Trim()
$catalogName = [regex]::Match($infText, '(?m)^CatalogFile\s*=\s*(.+)$').Groups[1].Value.Trim()
$sourceDir = Split-Path -Parent $SourceInf
$catalog = Join-Path $sourceDir $catalogName
$sys = Join-Path $sourceDir 'vbaudio_cable64_win10.sys'
$catalogSig = Get-AuthenticodeSignature -LiteralPath $catalog
$sysSig = Get-AuthenticodeSignature -LiteralPath $sys
$plan = [ordered]@{
    mode='READ_ONLY_PLAN'; systemChanged=$false; installationExecuted=$false
    installed=[ordered]@{ service=$service.Name; state=$service.State; path=$installedPath; sha256=(Get-FileHash -LiteralPath $installedPath).Hash; pnp=@($instances|Select-Object DeviceName,DriverVersion,DriverDate,InfName,DeviceID) }
    proposed=[ordered]@{ inf=$SourceInf; driverVer=$version; sys=$sys; catalog=$catalog; infSha256=(Get-FileHash -LiteralPath $SourceInf).Hash; sysSha256=(Get-FileHash -LiteralPath $sys).Hash; catalogSha256=(Get-FileHash -LiteralPath $catalog).Hash; catalogSignature="$($catalogSig.Status)"; sysSignature="$($sysSig.Status)" }
    requirements=@('Explicit user approval for a host kernel-driver update','Stop sessions using the virtual cable without killing applications automatically','Create and verify a Windows restore point or system snapshot','Export the installed OEM driver package and retain this plan','Update the selected driver only; no Windows defaults, REAPER/UAD configuration or test signing changes','Reboot may be required; no automatic reboot','Repeat native pair and NL route continuity tests before accepting the new driver')
    rollback=@('Reinstall exported original OEM INF from the backup if the update fails','Reboot if requested by Windows','Use the verified system restore point if driver rollback does not restore the prior state')
    approvalRequired=$true
}
$plan | ConvertTo-Json -Depth 9 | Set-Content -LiteralPath (Join-Path $OutputDir 'plan.json') -Encoding utf8
$steps = @'
# Reviewable host update procedure. NOT EXECUTED by Prepare-VirtualDriverUpdate.
# Run only after explicit approval, in Windows PowerShell as Administrator,
# outside an active audio session. Substitute values from plan.json.
# 1. Create a restore point using Checkpoint-Computer and VERIFY it exists.
#    If protection is unavailable, STOP and use a verified system snapshot.
# 2. Export the installed package:
#    pnputil /export-driver <installed-oem.inf> <new-backup-directory>
#    Verify the exported INF/CAT/SYS exist and record SHA256 before continuing.
# 3. Verify the candidate hashes/signatures still match plan.json.
# 4. Update only the chosen driver:
#    pnputil /add-driver <absolute-source-inf-from-plan> /install
#    Save stdout/stderr/exit code. Do not uninstall unrelated devices/packages.
#    If Windows does not select the new package, STOP: inspect its ranking;
#    do not delete the running driver or force a removal.
# 5. Do not change TESTSIGNING, Secure Boot, audio defaults, REAPER or Console.
#    Do not reboot automatically. Report a required reboot to the user.
# 6. After restart verify Win32_SystemDriver and PnP show the NEW driver,
#    then rerun native-pair and Test-SignedEndpointRoute checks with explicit
#    render/capture endpoints. Tone levels alone are not a continuity PASS.
'@
$steps | Set-Content -LiteralPath (Join-Path $OutputDir 'REVIEW-UPGRADE.ps1') -Encoding utf8
[pscustomobject]@{mode=$plan.mode;installedVersion=($instances.DriverVersion -join ',');proposedVersion=$version;catalog=$catalogSig.Status;sys=$sysSig.Status;plan=(Join-Path $OutputDir 'plan.json')}
