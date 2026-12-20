#requires -Version 5.1
<#
.SYNOPSIS
    Local Chrome getUserMedia check through one explicit virtual render/capture pair.
.DESCRIPTION
    Requires an idle pair, an existing router/checker, and installed Chrome.
    Uses a new browser profile and localhost-only HTTP/CDP. Permission is granted
    before enumeration; no default physical microphone or fake audio device is used.
    No remote call, WebRTC transmission, audio recording or audible monitor.
    Reference: https://developer.chrome.com/blog/audiocontext-setsinkid
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$LabDirectory,
    [Parameter(Mandatory)][string]$RenderEndpoint,
    [Parameter(Mandatory)][string]$CaptureEndpoint,
    [string]$OutputDirectory = '',
    [string]$ChromeExe = ''
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$vmSystem = Get-CimInstance Win32_ComputerSystem
if ($env:COMPUTERNAME -ne 'TESTNLMATRIX' -or $vmSystem.Manufacturer -notmatch 'VMware') {
    throw 'This audio smoke test is restricted to the NL VMware guest'
}
$lab = (Resolve-Path -LiteralPath $LabDirectory).Path.TrimEnd('\')
if (-not $OutputDirectory) { $OutputDirectory = Join-Path $lab ('chrome-smoke-' + [guid]::NewGuid().ToString('N')) }
$output = [IO.Path]::GetFullPath($OutputDirectory)
if (-not $output.StartsWith($lab + '\', [StringComparison]::OrdinalIgnoreCase)) { throw 'Output directory must remain inside the selected lab' }
if (Test-Path -LiteralPath $output) { throw 'Use a fresh output directory for every browser smoke run' }
New-Item -ItemType Directory -Path $output | Out-Null
$profile = Join-Path $output 'chrome-profile'
$router = Join-Path $lab 'NLMatrixRouter.exe'
$checker = Join-Path $lab 'NLMatrixEndpointCheck.exe'
$html = Join-Path $PSScriptRoot 'chrome-audio-smoke.html'
$utf8 = New-Object Text.UTF8Encoding($false)
$checks = New-Object 'System.Collections.Generic.List[object]'
$routerProcess = $null; $chromeProcess = $null; $socket = $null; $listener = $null
$routerHash = (Get-FileHash -LiteralPath $router -Algorithm SHA256).Hash
$checkerHash = (Get-FileHash -LiteralPath $checker -Algorithm SHA256).Hash
$script:cdpSequence = 0
$failure = $null
$browserResult = $null
$permissionGranted = $false
$control = Join-Path $output 'router-stop.txt'
function Save-Json([string]$Path, $Value) { [IO.File]::WriteAllText($Path, ($Value | ConvertTo-Json -Depth 35), $utf8) }
function Record([string]$Name, [bool]$Pass, $Detail) { $checks.Add([ordered]@{ name=$Name; pass=$Pass; details=$Detail }) }
function Start-Owned([string]$Name, [string]$Exe, [string[]]$Arguments) {
    $quoted = @($Arguments | ForEach-Object { '"' + $_ + '"' })
    $child = Start-Process -FilePath $Exe -ArgumentList $quoted -WindowStyle Hidden -PassThru `
        -RedirectStandardOutput (Join-Path $output ($Name + '.stdout.log')) -RedirectStandardError (Join-Path $output ($Name + '.stderr.log'))
    $null = $child.Handle
    return $child
}
function Invoke-Cdp([string]$Method, $Params) {
    $script:cdpSequence++
    $id = $script:cdpSequence
    $payload = @{id=$id;method=$Method;params=$Params} | ConvertTo-Json -Depth 12 -Compress
    [IO.File]::AppendAllText((Join-Path $output 'cdp-requests.jsonl'), $payload + [Environment]::NewLine, $utf8)
    $bytes = [Text.Encoding]::UTF8.GetBytes($payload)
    $cancel = [Threading.CancellationTokenSource]::new(10000)
    $memory = [IO.MemoryStream]::new()
    try {
        $null=$socket.SendAsync([ArraySegment[byte]]::new($bytes), [Net.WebSockets.WebSocketMessageType]::Text, $true, $cancel.Token).GetAwaiter().GetResult()
        $buffer = New-Object byte[] 16384
        while ($true) {
            $frame = $socket.ReceiveAsync([ArraySegment[byte]]::new($buffer), $cancel.Token).GetAwaiter().GetResult()
            if ($frame.MessageType -eq [Net.WebSockets.WebSocketMessageType]::Close) { throw 'Chrome closed the debug connection' }
            $memory.Write($buffer,0,$frame.Count)
            if ($memory.Length -gt 1048576) { throw 'Unexpectedly large CDP response' }
            if (-not $frame.EndOfMessage) { continue }
            $message = [Text.Encoding]::UTF8.GetString($memory.ToArray()) | ConvertFrom-Json
            $memory.SetLength(0)
            $memory.Position=0
            if ($null -eq $message.PSObject.Properties['id'] -or $message.id -ne $id) { continue }
            if ($null -ne $message.PSObject.Properties['error']) { throw ('CDP error: ' + ($message.error | ConvertTo-Json -Compress)) }
            [IO.File]::AppendAllText((Join-Path $output 'cdp-responses.jsonl'),($message|ConvertTo-Json -Depth 15 -Compress)+[Environment]::NewLine,$utf8)
            return $message.result
        }
    } finally { $cancel.Dispose(); $memory.Dispose() }
}
try {
    if (-not $ChromeExe) {
        $candidates = @((Join-Path $env:ProgramFiles 'Google\Chrome\Application\chrome.exe'),
            (Join-Path ${env:ProgramFiles(x86)} 'Google\Chrome\Application\chrome.exe'),
            (Join-Path $env:LOCALAPPDATA 'Google\Chrome\Application\chrome.exe'))
        $ChromeExe = @($candidates | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1)[0]
    }
    $ChromeExe = (Resolve-Path -LiteralPath $ChromeExe).Path
    if (-not (Test-Path -LiteralPath $html)) { throw 'The colocated chrome-audio-smoke.html payload is missing' }
    Save-Json (Join-Path $output 'identity.json') @{
        routerSha256=$routerHash; checkerSha256=$checkerHash; htmlSha256=(Get-FileHash -LiteralPath $html -Algorithm SHA256).Hash
        chromePath=$ChromeExe; chromeFileVersion=(Get-Item -LiteralPath $ChromeExe).VersionInfo.FileVersion
        browserProfile=$profile; captureEndpoint=$CaptureEndpoint; renderEndpoint=$RenderEndpoint
    }
    foreach ($entry in @(@{name='render';endpoint=$RenderEndpoint},@{name='capture';endpoint=$CaptureEndpoint})) {
        $probe = Start-Owned ('probe-' + $entry.name) $checker @('--probe','--endpoint',$entry.endpoint)
        if (-not $probe.WaitForExit(10000)) { $probe.Kill(); throw 'Endpoint probe timed out' }
        $probeCode=$probe.ExitCode; $probe.Dispose()
        $metrics=Get-Content -LiteralPath (Join-Path $output ('probe-'+$entry.name+'.stdout.log')) -Raw | ConvertFrom-Json
        $endpoints=@($metrics.endpoints | Where-Object { $_.direction -eq $entry.name })
        $idle=$probeCode -eq 0 -and $endpoints.Count -eq 1 -and $endpoints[0].sessionsKnown -and $endpoints[0].activeOtherSessions -eq 0
        Record ('idle-'+$entry.name) $idle $metrics
        if (-not $idle) { throw 'Selected endpoint is unavailable, ambiguous or busy; no router/browser audio started' }
    }
    $configPath=Join-Path $output 'router.json'
    Save-Json $configPath @{
        version=3; name='NL local browser virtual microphone smoke'; asio=''; devices=@(); graphClock='independent'; graphSampleRate=48000; graphBuffer=256
        engine=@{bufferMode='balanced'}
        sources=@(
            @{id='left';type='test';channels=@(0);baseFrequency=1000;level=0.10;enabled=$true},
            @{id='right';type='test';channels=@(0);baseFrequency=2000;level=0.10;enabled=$true}
        )
        destinations=@(@{id='send';type='render';endpoint=$RenderEndpoint;channels=@(0,1);enabled=$true})
        routes=@(
            @{source='left';destination='send';channelMap=@(0,-1);gainDb=0},
            @{source='right';destination='send';channelMap=@(-1,0);gainDb=0}
        )
    }
    $routerProcess=Start-Owned 'router' $router @('--config',$configPath,'--control',$control,'--telemetry',(Join-Path $output 'router.telemetry.log'),'--seconds','60')
    Start-Sleep -Milliseconds 1200
    if ($routerProcess.HasExited) { throw 'Owned router exited before browser capture' }

    $portProbe=[Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback,0)
    $portProbe.Start(); $httpPort=$portProbe.LocalEndpoint.Port; $portProbe.Stop()
    $origin='http://127.0.0.1:'+$httpPort
    $url=$origin+'/chrome-audio-smoke.html'
    $listener=[Net.HttpListener]::new()
    $listener.Prefixes.Add($origin+'/'); $listener.Start()
    $httpTask=$listener.GetContextAsync()
    $chromeArguments=@(('--user-data-dir='+$profile),'--remote-debugging-address=127.0.0.1','--remote-debugging-port=0',
        '--no-first-run','--no-default-browser-check','--disable-background-networking','--disable-component-update','--disable-sync','--disable-extensions',
        '--use-fake-ui-for-media-stream','--autoplay-policy=no-user-gesture-required','--new-window',$url)
    # Permission UI automation only. Never add --use-fake-device-for-media-stream.
    $chromeProcess=Start-Owned 'chrome' $ChromeExe $chromeArguments
    if (-not $httpTask.Wait(15000)) { throw 'Chrome did not request the isolated localhost page' }
    $request=$httpTask.GetAwaiter().GetResult()
    if ($request.Request.RawUrl -ne '/chrome-audio-smoke.html') { throw 'Unexpected local page request' }
    $page=[IO.File]::ReadAllBytes($html)
    $request.Response.ContentType='text/html; charset=utf-8'
    $request.Response.Headers['Cache-Control']='no-store'
    $request.Response.Headers['Content-Security-Policy']="default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; connect-src 'none'; media-src 'none'"
    $request.Response.ContentLength64=$page.Length
    $request.Response.OutputStream.Write($page,0,$page.Length); $request.Response.Close()
    $listener.Stop(); $listener.Close(); $listener=$null

    $activePort=Join-Path $profile 'DevToolsActivePort'
    $deadline=[DateTime]::UtcNow.AddSeconds(15)
    while (-not (Test-Path -LiteralPath $activePort)) {
        if ([DateTime]::UtcNow -gt $deadline -or $chromeProcess.HasExited) { throw 'Chrome did not expose its own debug port' }
        Start-Sleep -Milliseconds 100
    }
    $debugPort=[int](@(Get-Content -LiteralPath $activePort)[0])
    if ($debugPort -lt 1 -or $debugPort -gt 65535) { throw 'Invalid isolated browser debug port' }
    # Windows PowerShell 5.1 may wrap an Invoke-RestMethod JSON array as one
    # pipeline object. Enumerate decoded entries explicitly, rather than letting
    # property enumeration accidentally select the entire target array.
    $pageObjects=(Invoke-WebRequest -Uri ('http://127.0.0.1:'+$debugPort+'/json/list') -UseBasicParsing -TimeoutSec 5).Content | ConvertFrom-Json
    $target=@()
    foreach ($entry in $pageObjects) {
        if ($entry.type -eq 'page' -and $entry.url -eq $url) { $target += $entry }
    }
    if ($target.Count -ne 1) { throw 'Expected exactly one owned local page target' }
    $wsValue=$target[0].webSocketDebuggerUrl
    if ($wsValue -isnot [string] -or [string]::IsNullOrWhiteSpace($wsValue)) { throw 'Owned target debug URL must be one string' }
    $wsUri=[Uri]::new($wsValue,[UriKind]::Absolute)
    if ($wsUri.Host -ne '127.0.0.1' -and $wsUri.Host -ne 'localhost') { throw 'Debug socket is not loopback' }
    $socket=[Net.WebSockets.ClientWebSocket]::new()
    $connectCancel=[Threading.CancellationTokenSource]::new(10000)
    try { $socket.ConnectAsync($wsUri,$connectCancel.Token).GetAwaiter().GetResult() }
    finally { $connectCancel.Dispose() }
    $null=Invoke-Cdp 'Browser.grantPermissions' @{origin=$origin;permissions=@('audioCapture')}
    $permissionGranted=$true
    $null=Invoke-Cdp 'Runtime.enable' @{}
    $ready=Invoke-Cdp 'Runtime.evaluate' @{expression='typeof window.__NL_START';returnByValue=$true}
    Save-Json (Join-Path $output 'runtime-ready.json') $ready
    if ($ready.result.value -ne 'function') { throw 'The local test page script is not ready' }
    $settings=@{captureLabel=$CaptureEndpoint;seconds=4} | ConvertTo-Json -Compress
    $null=Invoke-Cdp 'Runtime.evaluate' @{expression=('window.__NL_START('+$settings+'); "started"');returnByValue=$true;userGesture=$true}
    $deadline=[DateTime]::UtcNow.AddSeconds(20)
    do {
        Start-Sleep -Milliseconds 250
        $value=Invoke-Cdp 'Runtime.evaluate' @{expression='JSON.stringify(window.__NL_RESULT)';returnByValue=$true}
        $browserResult=$value.result.value | ConvertFrom-Json
        if ([DateTime]::UtcNow -gt $deadline) { throw 'Browser measurement timed out' }
    } while ($browserResult.status -ne 'complete')
    Save-Json (Join-Path $output 'chrome-capture.json') $browserResult
    Record 'chrome-real-exact-virtual-input' ([bool]$browserResult.pass) $browserResult
    if (-not $browserResult.pass) { throw 'Chrome virtual microphone measurement failed; see chrome-capture.json' }
    Record 'own-router-still-running' (-not $routerProcess.HasExited) @{}
} catch {
    $failure=$_.Exception.Message
    [IO.File]::WriteAllText((Join-Path $output 'failure-detail.txt'),($_|Out-String)+[Environment]::NewLine+$_.ScriptStackTrace,$utf8)
    Record 'smoke-completed' $false @{error=$failure}
} finally {
    if ($listener) { $listener.Stop(); $listener.Close() }
    if ($socket) { $socket.Abort(); $socket.Dispose() }
    if ($chromeProcess) {
        if (-not $chromeProcess.HasExited) { & taskkill.exe /PID $chromeProcess.Id /T /F 2>&1 | Out-Null; $null=$chromeProcess.WaitForExit(5000) }
        $chromeProcess.Dispose()
    }
    # Chromium subprocesses can outlive a browser parent. Match this exact fresh
    # profile path, never a user's default profile or an unrelated Chrome PID.
    $remaining=@(Get-CimInstance Win32_Process -Filter "Name='chrome.exe'" -ErrorAction SilentlyContinue | Where-Object { $_.CommandLine -and $_.CommandLine.Contains($profile) })
    foreach ($owned in $remaining) { Stop-Process -Id $owned.ProcessId -Force -ErrorAction SilentlyContinue }
    if ($routerProcess) {
        $graceful=$false
        if (-not $routerProcess.HasExited) {
            [IO.File]::WriteAllText($control,'stop',$utf8)
            $graceful=$routerProcess.WaitForExit(10000)
            if (-not $graceful) { & taskkill.exe /PID $routerProcess.Id /T /F 2>&1 | Out-Null; $null=$routerProcess.WaitForExit(5000) }
        }
        $routerCode=$routerProcess.ExitCode
        Record 'own-router-stopped-gracefully' ($graceful -and $routerCode -eq 0) @{exitCode=$routerCode}
        $routerProcess.Dispose()
    }
    $profileRemoved=$true
    if (Test-Path -LiteralPath $profile) {
        $resolvedProfile=[IO.Path]::GetFullPath($profile)
        if (-not $resolvedProfile.StartsWith($output.TrimEnd('\')+'\',[StringComparison]::OrdinalIgnoreCase) -or [IO.Path]::GetFileName($resolvedProfile) -ne 'chrome-profile') { throw 'Profile cleanup path left the owned output directory' }
        try { Remove-Item -LiteralPath $resolvedProfile -Recurse -Force -ErrorAction Stop }
        catch { $profileRemoved=$false }
    }
    Record 'owned-browser-profile-cleaned' $profileRemoved @{}
    Record 'router-checker-unchanged' ($routerHash -eq (Get-FileHash -LiteralPath $router -Algorithm SHA256).Hash -and $checkerHash -eq (Get-FileHash -LiteralPath $checker -Algorithm SHA256).Hash) @{}
    $passed=-not $failure -and @($checks | Where-Object { -not $_.pass }).Count -eq 0
    Save-Json (Join-Path $output 'summary.json') @{
        suite='chrome-real-virtual-microphone-smoke';verdict=$(if(-not $passed){'FAIL'}elseif($browserResult.continuityWarning){'PASS_WITH_BROWSER_TRANSIENTS'}else{'PASS'});pass=$passed;error=$failure
        checks=@($checks.ToArray());routerSha256=$routerHash;checkerSha256=$checkerHash
        samplesPersisted=$false;fakeAudioDeviceUsed=$false;permissionPregranted=$permissionGranted
        scope='Local Chrome Windows virtual capture with synthetic NL tones. No remote call, network media, WAV recording or continuity certification.'
    }
    Write-Host ('Summary: '+(Join-Path $output 'summary.json'))
}
if(-not $passed){exit 1}
exit 0
