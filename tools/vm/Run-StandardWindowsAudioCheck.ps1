#requires -Version 5.1
<#
.SYNOPSIS
    Deploys, launches and collects the signed-driver Windows audio VM check.
.DESCRIPTION
    Uses existing NLVM credentials without printing them. Installs no driver.
    Each deployment gets its own directory below C:\NLMatrixLab\20261117.
    Deploy is the default; Run starts the guest worker asynchronously; Collect
    fetches and verifies completed evidence. Use the same OutputDir for all stages.
    Coordinate VM readiness/snapshots and driver installation outside this script.
#>
[CmdletBinding()]
param(
    [ValidateSet('Deploy', 'Run', 'Collect')][string]$Stage = 'Deploy',
    [string]$RenderEndpoint = '',
    [string]$CaptureEndpoint = '',
    [string]$ExpectedDriverName = '',
    [Alias('GuestRoot')][string]$GuestLabRoot = 'C:\NLMatrixLab\20261117',
    [string]$OutputDir = '',
    [string]$RouterExe = '',
    [string]$MixerExe = '',
    [string]$EndpointCheckExe = '',
    [ValidateRange(0, 20)][int]$SoakSeconds = 10,
    # Optional coordinated script contract: -LabDirectory and -OutputDirectory.
    [string]$LegacyCheckScript = '',
    [string[]]$LegacyArtifacts = @()
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$workspace = Split-Path (Split-Path -Parent $PSScriptRoot) -Parent
. (Join-Path $PSScriptRoot 'NLVM.ps1')
$utf8 = New-Object Text.UTF8Encoding($false)
function Save-Json([string]$Path, $Value) {
    [IO.File]::WriteAllText($Path, ($Value | ConvertTo-Json -Depth 20), $utf8)
}
function Assert-LabPath([string]$Path) {
    if ($Path -notmatch '^C:\\NLMatrixLab\\[A-Za-z0-9_\-\\]+$' -or $Path.Contains('..')) {
        throw 'Guest path must remain below C:\NLMatrixLab and contain only letters, digits, dash, underscore and separators'
    }
}
if (-not $OutputDir) {
    if ($Stage -ne 'Deploy') { throw 'Run and Collect require the OutputDir returned by Deploy' }
    $OutputDir = Join-Path $workspace ('reports\vm-standard-audio\' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
}
$OutputDir = [IO.Path]::GetFullPath($OutputDir)
$statePath = Join-Path $OutputDir 'deployment.json'

if ($Stage -eq 'Deploy') {
    if (-not $RenderEndpoint -or -not $CaptureEndpoint -or -not $ExpectedDriverName) { throw 'Deploy needs explicit RenderEndpoint, CaptureEndpoint and ExpectedDriverName' }
    Assert-LabPath $GuestLabRoot
    if (Test-Path -LiteralPath $OutputDir) { throw 'Use a fresh host OutputDir for each deployment' }
    New-Item -ItemType Directory -Path $OutputDir | Out-Null
    $staging = Join-Path $OutputDir 'payload'
    New-Item -ItemType Directory -Path $staging | Out-Null
    $guest = $GuestLabRoot.TrimEnd('\') + '\run-' + [guid]::NewGuid().ToString('N')
    Assert-LabPath $guest
    if (-not $RouterExe) { $RouterExe = Join-Path $workspace 'app\build\NLMatrixRouter_artefacts\Release\NLMatrixRouter.exe' }
    if (-not $MixerExe) { $MixerExe = Join-Path $workspace 'app\build\NLMatrixMixer_artefacts\Release\NL Audio Mixer.exe' }
    if (-not $EndpointCheckExe) { $EndpointCheckExe = Join-Path $workspace 'app\build\NLMatrixEndpointCheck.exe' }
    $payload = [ordered]@{
        'NLMatrixRouter.exe' = $RouterExe
        'NL Audio Mixer.exe' = $MixerExe
        'NLMatrixEndpointCheck.exe' = $EndpointCheckExe
        'Test-SignedEndpointRoute.ps1' = Join-Path $workspace 'tools\Test-SignedEndpointRoute.ps1'
        'Run-StandardWindowsAudioCheck.Guest.ps1' = Join-Path $PSScriptRoot 'Run-StandardWindowsAudioCheck.Guest.ps1'
    }
    $legacyName = ''
    if ($LegacyCheckScript) {
        $legacyName = [IO.Path]::GetFileName($LegacyCheckScript)
        if ($payload.Contains($legacyName)) { throw 'Legacy script name collides with modern payload' }
        $payload[$legacyName] = $LegacyCheckScript
    }
    foreach ($artifact in $LegacyArtifacts) {
        $leaf = [IO.Path]::GetFileName($artifact)
        if ($payload.Contains($leaf)) { throw "Legacy artifact filename collision: $leaf" }
        $payload[$leaf] = $artifact
    }
    $entries = @()
    foreach ($name in $payload.Keys) {
        $source = (Resolve-Path -LiteralPath $payload[$name]).Path
        Copy-Item -LiteralPath $source -Destination (Join-Path $staging $name)
        $entries += [ordered]@{ name = $name; sha256 = (Get-FileHash -LiteralPath (Join-Path $staging $name) -Algorithm SHA256).Hash }
    }
    Save-Json (Join-Path $staging 'payload-manifest.json') @{ files = $entries }
    Save-Json (Join-Path $staging 'run-spec.json') @{
        renderEndpoint = $RenderEndpoint; captureEndpoint = $CaptureEndpoint; expectedDriverName = $ExpectedDriverName
        soakSeconds = $SoakSeconds; legacyScriptName = $legacyName
    }
    # Only create the fresh lab directory. Existing applications are untouched.
    $mkdir = NL-Exec ('if not exist "' + $guest + '" mkdir "' + $guest + '"') -TimeoutSec 20
    if ($mkdir -notmatch 'EXITCODE=0') { throw 'Guest lab directory could not be created' }
    foreach ($file in Get-ChildItem -LiteralPath $staging -File) {
        NL-CopyTo $file.FullName ($guest + '\' + $file.Name) | Out-Null
    }
    # Read back every deployed file before permitting runtime.
    $readback = Join-Path $OutputDir 'readback'
    New-Item -ItemType Directory -Path $readback | Out-Null
    foreach ($file in Get-ChildItem -LiteralPath $staging -File) {
        $expected = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash
        $actual = NL-CopyFrom ($guest + '\' + $file.Name) (Join-Path $readback $file.Name)
        if ($actual -ne $expected) { throw "Guest deployment hash mismatch: $($file.Name)" }
    }
    Save-Json $statePath @{ guestDirectory = $guest; deployedAt = [DateTimeOffset]::Now.ToString('o'); outputDirectory = $OutputDir; payload = $entries; stage = 'DEPLOYED' }
    Write-Host ('DEPLOYED (hash verified): ' + $guest)
    Write-Host ('Next: -Stage Run -OutputDir "' + $OutputDir + '"')
    exit 0
}

$state = Get-Content -LiteralPath $statePath -Raw | ConvertFrom-Json
$guest = $state.guestDirectory
Assert-LabPath $guest
if ($Stage -eq 'Run') {
    if ($state.stage -ne 'DEPLOYED') { throw 'This deployment was already launched; use a new deployment for another run' }
    $command = 'powershell.exe -NoProfile -ExecutionPolicy Bypass -File ' + $guest + '\Run-StandardWindowsAudioCheck.Guest.ps1 -SpecPath ' + $guest + '\run-spec.json'
    $code = NL-RunDetached $command
    if ($code -ne 0) { throw "Guest worker launch failed: vmrun exit $code" }
    $state.stage = 'RUNNING'
    Save-Json $statePath $state
    Write-Host 'Guest worker launched asynchronously. Allow about 90 seconds; then Collect.'
    Write-Host ('Collect: -Stage Collect -OutputDir "' + $OutputDir + '"')
    exit 0
}

if ($state.stage -eq 'DEPLOYED') { throw 'Deployment has not been launched' }
$completedPath = Join-Path $OutputDir 'completed.json'
try { NL-CopyFrom ($guest + '\completed.json') $completedPath | Out-Null }
catch { Write-Host 'Guest evidence is not complete yet. Run Collect later; no test was restarted.'; exit 2 }
$completed = Get-Content -LiteralPath $completedPath -Raw | ConvertFrom-Json
$archivePath = Join-Path $OutputDir 'evidence.zip'
$archiveHash = NL-CopyFrom ($guest + '\evidence.zip') $archivePath
if ($archiveHash -ne $completed.archiveSha256) { throw 'Guest evidence archive hash mismatch' }
$expanded = Join-Path $OutputDir 'collected'
if (Test-Path -LiteralPath $expanded) { throw 'Evidence already collected; retain the first verified collection' }
Expand-Archive -LiteralPath $archivePath -DestinationPath $expanded
$evidence = Join-Path $expanded 'evidence'
$manifest = Get-Content -LiteralPath (Join-Path $evidence 'artifact-manifest.json') -Raw | ConvertFrom-Json
$verified = 0
foreach ($entry in $manifest.files) {
    $candidate = [IO.Path]::GetFullPath((Join-Path $evidence $entry.relativePath))
    if (-not $candidate.StartsWith($evidence.TrimEnd('\') + '\', [StringComparison]::OrdinalIgnoreCase)) { throw 'Artifact manifest leaves collection directory' }
    if ((Get-FileHash -LiteralPath $candidate -Algorithm SHA256).Hash -ne $entry.sha256) { throw "Collected artifact hash mismatch: $($entry.relativePath)" }
    $verified++
}
$summary = Get-Content -LiteralPath (Join-Path $evidence 'summary.json') -Raw | ConvertFrom-Json
Save-Json (Join-Path $OutputDir 'collection.json') @{ archiveSha256 = $archiveHash; verifiedArtifacts = $verified; guestDirectory = $guest; verdict = $summary.verdict; summaryPath = (Join-Path $evidence 'summary.json') }
$state.stage = 'COLLECTED'
Save-Json $statePath $state
Write-Host ('Guest result: ' + $summary.verdict + '; verified artifacts: ' + $verified)
Write-Host ('Summary: ' + (Join-Path $evidence 'summary.json'))
if (-not $summary.pass) { exit 1 }
exit 0
