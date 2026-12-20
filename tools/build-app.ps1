param(
    [string[]]$Targets = @('NLMatrixRouter'),
    [string]$Configuration = 'Release',
    [switch]$Reconfigure
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
# pwsh -File passes comma-separated targets as one string; accept both that
# form and an actual PowerShell string array.
$Targets = @($Targets | ForEach-Object { $_ -split ',' } | ForEach-Object { $_.Trim() } | Where-Object { $_ })
foreach ($target in $Targets) {
    if ($target -notmatch '^[A-Za-z0-9_]+$') { throw "Invalid build target: $target" }
}
$cmake = 'D:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
$vcvars = 'D:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
if (-not (Test-Path $cmake)) { throw "cmake not found: $cmake" }
if (-not (Test-Path $vcvars)) { throw "vcvars64 not found: $vcvars" }
if ($Reconfigure) {
    # Configure inside the same vcvars environment as the build: a bare cmake
    # has no Ninja and no C/C++ compiler on PATH, so a standalone reconfigure
    # always fails.  CMAKE_BUILD_TYPE is required because the Ninja generator is
    # single-configuration and defaults to Debug, which links the debug CRT
    # against the targets' static (/MT) runtime and fails with unresolved
    # _CrtDbgReport/_malloc_dbg.
    $cfg = '"' + $vcvars + '" >nul && "' + $cmake + '" -S "' + (Join-Path $root 'app') + '" -B "' + (Join-Path $root 'app\build') + '" -G Ninja -DCMAKE_BUILD_TYPE=' + $Configuration
    cmd /c $cfg 2>&1 | ForEach-Object { $_ }
    if ($LASTEXITCODE -ne 0) { throw 'cmake configure failed' }
}
$targetArgs = ($Targets | ForEach-Object { "--target $_" }) -join ' '
$cmd = '"' + $vcvars + '" >nul && "' + $cmake + '" --build "' + (Join-Path $root 'app\build') + '" --config ' + $Configuration + ' ' + $targetArgs
cmd /c $cmd 2>&1 | ForEach-Object { $_ }
exit $LASTEXITCODE
