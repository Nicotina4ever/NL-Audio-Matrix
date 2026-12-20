#requires -Version 5.1
[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$OutputPath)
$ErrorActionPreference='Continue'
$identity=[Security.Principal.WindowsIdentity]::GetCurrent()
$principal=New-Object Security.Principal.WindowsPrincipal($identity)
$os=Get-CimInstance Win32_OperatingSystem
$bcd=(& "$env:windir\System32\bcdedit.exe" /enum '{current}' 2>&1 | Out-String)
$drivers=@(Get-CimInstance Win32_PnPSignedDriver | Where-Object { $_.DeviceClass -eq 'MEDIA' } | Select-Object DeviceName,DeviceID,DriverVersion,DriverDate,InfName,IsSigned,DriverProviderName)
$services=@(Get-CimInstance Win32_SystemDriver | Where-Object { $_.Name -match 'VBAudio|VBMatrix|NLMatrix|sysvad|Focusrite' } | Select-Object Name,State,PathName,StartMode)
$focusrite=@(Get-PnpDevice -Class MEDIA -PresentOnly | Where-Object FriendlyName -Match 'Focusrite|Scarlett' | Select-Object Status,FriendlyName,InstanceId)
$endpoints=@(Get-PnpDevice -Class AudioEndpoint -PresentOnly | Select-Object Status,FriendlyName,InstanceId)
$result=[ordered]@{
    computer=$env:COMPUTERNAME;user=$identity.Name;admin=$principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
    os=[ordered]@{caption=$os.Caption;version=$os.Version;lastBoot=$os.LastBootUpTime;localTime=(Get-Date).ToString('o')}
    bcd=$bcd;testSigningEnabled=[bool]($bcd -match '(?im)^\s*testsigning\s+(Yes|Si|Sì)\s*$')
    mediaDrivers=$drivers;driverServices=$services;focusritePresent=$focusrite;audioEndpoints=$endpoints
    chromeInstalled=(Test-Path -LiteralPath 'C:\Program Files\Google\Chrome\Application\chrome.exe')
    pwshInstalled=(Test-Path -LiteralPath 'C:\Program Files\PowerShell\7\pwsh.exe')
    nlPrograms=@(Get-Process -ErrorAction SilentlyContinue | Where-Object ProcessName -match '^NLMatrix|^NL Audio Mixer|^VBAudioMatrix' | Select-Object ProcessName,Id,Path)
}
New-Item -ItemType Directory -Path (Split-Path -Parent $OutputPath) -Force | Out-Null
$result|ConvertTo-Json -Depth 9|Set-Content -LiteralPath $OutputPath -Encoding utf8
Write-Output "Guest state saved: $OutputPath"
