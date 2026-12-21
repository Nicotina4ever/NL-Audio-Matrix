param(
    [string]$Configuration = "Release",
    [switch]$Rebuild
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$sysvad = Join-Path $PSScriptRoot "sysvad-nl"
$package = Join-Path $PSScriptRoot "package"
$msbuild = "D:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe"
$makecat = "C:\Program Files (x86)\Windows Kits\10\bin\10.0.26100.0\x86\makecat.exe"
$signtool = "C:\Program Files (x86)\Windows Kits\10\bin\10.0.26100.0\x86\signtool.exe"
$cert = Join-Path $PSScriptRoot "test-certs\NLMatrixTest.pfx"

if (-not (Test-Path $msbuild)) { throw "MSBuild not found: $msbuild" }
New-Item -ItemType Directory -Force -Path $package | Out-Null

# The WDK is kept as a local NuGet cache, not committed.  If it is missing
# (for example after a cleanup), restore it instead of failing with an
# unresolved include path.  Nothing global is installed.
$wdkRoot = Join-Path $root "tools\wdk-packages"
if (-not (Test-Path $wdkRoot)) {
    Write-Host "WDK cache missing, restoring from NuGet..."
    $nuget = Join-Path $root "tools\nuget.exe"
    if (-not (Test-Path $nuget)) { throw "nuget.exe not found: $nuget" }
    New-Item -ItemType Directory -Force -Path $wdkRoot | Out-Null
    & $nuget install Microsoft.Windows.WDK.x64 -Version 10.0.26100.6584 `
        -OutputDirectory $wdkRoot -ExcludeVersion -NonInteractive
    if ($LASTEXITCODE -ne 0) { throw "WDK restore failed" }
}
$wdkC = Join-Path $wdkRoot "microsoft.windows.wdk.x64\10.0.26100.6584\c"
if (-not (Test-Path $wdkC)) {
    # nuget install -ExcludeVersion lays the WDK out as Microsoft.Windows.WDK.x64\c;
    # Directory.Build.props expects the versioned path, so bridge it with a junction.
    $restoredC = Join-Path $wdkRoot "Microsoft.Windows.WDK.x64\c"
    if (Test-Path $restoredC) {
        New-Item -ItemType Directory -Path (Split-Path -Parent $wdkC) -Force | Out-Null
        New-Item -ItemType Junction -Path $wdkC -Target $restoredC | Out-Null
    }
}
if (-not (Test-Path $wdkC)) { throw "WDK content not found: $wdkC" }

$common = @("/m", "/p:Configuration=$Configuration", "/p:Platform=x64",
            "/p:EnableTestSign=false", "/p:EnableInf2cat=false",
            "/p:ApiValidator_Enable=false", "/v:minimal", "/nologo")

& $msbuild (Join-Path $sysvad "EndpointsCommon\EndpointsCommon.vcxproj") @common
if ($LASTEXITCODE -ne 0) { throw "EndpointsCommon build failed" }

& $msbuild (Join-Path $sysvad "TabletAudioSample\TabletAudioSample.vcxproj") @common
if ($LASTEXITCODE -ne 0) { throw "driver build failed" }

$out = Join-Path $sysvad "TabletAudioSample\x64\$Configuration"
Copy-Item (Join-Path $out "NLMatrixAudio.sys") $package -Force
Copy-Item (Join-Path $out "ComponentizedAudioSample.inf") $package -Force
$devcon = Join-Path $wdkC "tools\10.0.26100.0\x64\devcon.exe"
if (Test-Path $devcon) { Copy-Item $devcon $package -Force }
$cer = Join-Path $PSScriptRoot "test-certs\NLMatrixTest.cer"
if (Test-Path $cer) { Copy-Item $cer $package -Force }

$cdf = Join-Path $package "NLMatrixAudio.cdf"
@"
[CatalogHeader]
Name=sysvad.cat
ResultDir=$package
CatalogVersion=2
HashAlgorithms=SHA256

[CatalogFiles]
<HASH>NLMatrixAudio.sys=$package\NLMatrixAudio.sys
<HASH>ComponentizedAudioSample.inf=$package\ComponentizedAudioSample.inf
"@ | Set-Content -LiteralPath $cdf -Encoding ASCII
Remove-Item (Join-Path $package "sysvad.cat") -Force -ErrorAction SilentlyContinue

# Sign the driver image first (embedded SHA-256 signature), then build the
# SHA-256 catalog over the signed image.  Windows 10 26H2 / Windows 11 reject
# SHA-1 catalog hashes for kernel drivers with code 52/577 ("file hash could
# not be found"), so the catalog must be CatalogVersion 2 with SHA-256 hashes.
if (Test-Path $cert) {
    & $signtool sign /f $cert /p "nlmatrix-dev" /fd SHA256 /a (Join-Path $package "NLMatrixAudio.sys") | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "driver image signing failed" }
}
& $makecat -v $cdf | Out-Null
if ($LASTEXITCODE -ne 0) { throw "makecat failed" }

if (Test-Path $cert) {
    & $signtool sign /f $cert /p "nlmatrix-dev" /fd SHA256 /a (Join-Path $package "sysvad.cat") | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "catalog signing failed" }
}

Write-Host "Package ready: $package"
Get-ChildItem $package | Select-Object Name, Length
