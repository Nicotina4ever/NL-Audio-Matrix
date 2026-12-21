param(
    [Parameter(Position=0)][ValidateSet('status','start','stop','restart','configure')][string]$Action = 'status',
    [int]$Slots = 0,
    [switch]$Quiet
)
$ErrorActionPreference = 'Stop'
$script:AppTitle = 'NL Audio Matrix - VB-Matrix engine'
$script:DataDir = Join-Path $env:LOCALAPPDATA 'NL Audio Matrix\VBMatrix'
$script:ConfigPath = Join-Path $script:DataDir 'engine.xml'
$script:BackupDir = Join-Path $script:DataDir 'backup'
$script:BackupMarker = Join-Path $script:DataDir 'backup.pending'
$script:LogPath = Join-Path $script:DataDir 'engine.log'
$script:Docs = Join-Path $env:USERPROFILE 'Documents'
$script:SettingsDirs = @((Join-Path $script:Docs 'VBAudioMatrix'), (Join-Path $script:Docs 'VBAudioMatrixCoconut'))
$script:RegKeys = @('HKCU\VB-Audio\VBAudioMatrix', 'HKCU\VB-Audio\VBAudioMatrixCoconut')
$script:ExeCandidates = @(
    'C:\Program Files (x86)\VB\VBAudioMatrix\VBAudioMatrixCoconut_x64.exe',
    'C:\Program Files (x86)\VB\VBAudioMatrix\VBAudioMatrix_x64.exe',
    'C:\Program Files\VB\VBAudioMatrix\VBAudioMatrixCoconut_x64.exe',
    'C:\Program Files\VB\VBAudioMatrix\VBAudioMatrix_x64.exe'
)
$script:ProcessNames = @('VBAudioMatrixCoconut_x64','VBAudioMatrix_x64','VBAudioMatrixCoconut','VBAudioMatrix')

function Ensure-DataDir {
    if (-not (Test-Path -LiteralPath $script:DataDir)) { New-Item -ItemType Directory -Force -Path $script:DataDir | Out-Null }
}
function Write-Log([string]$Message) {
    try { Ensure-DataDir; Add-Content -LiteralPath $script:LogPath -Value ((Get-Date -Format 'yyyy-MM-dd HH:mm:ss') + ' ' + $Message) -Encoding UTF8 } catch {}
}
function Show-Box([string]$Text, [string]$Icon = 'Information') {
    if ($Quiet) { return }
    try {
        Add-Type -AssemblyName System.Windows.Forms
        $i = [System.Windows.Forms.MessageBoxIcon]::Information
        if ($Icon -eq 'Error') { $i = [System.Windows.Forms.MessageBoxIcon]::Error }
        elseif ($Icon -eq 'Warning') { $i = [System.Windows.Forms.MessageBoxIcon]::Warning }
        [void][System.Windows.Forms.MessageBox]::Show($Text, $script:AppTitle, [System.Windows.Forms.MessageBoxButtons]::OK, $i)
    } catch {}
}
function Invoke-Native([string]$File, [string[]]$Arguments) {
    $old = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try { & $File @Arguments 2>$null | Out-Null } catch {} finally { $ErrorActionPreference = $old }
}
function Get-AppExe {
    foreach ($c in $script:ExeCandidates) { if (Test-Path -LiteralPath $c) { return $c } }
    return $null
}
function Get-AppProcess {
    foreach ($n in $script:ProcessNames) {
        $p = Get-Process -Name $n -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($p) { return $p }
    }
    return $null
}
try {
    Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public class NLMatrixVBWin {
    public delegate bool EnumWindowsProc(IntPtr hWnd, IntPtr lParam);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumWindowsProc lpEnumFunc, IntPtr lParam);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr hWnd, StringBuilder sb, int max);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint pid);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr hWnd, int nCmdShow);
    public static void HideOrClose(uint pid, bool closeAbout) {
        EnumWindows((h, l) => {
            uint p; GetWindowThreadProcessId(h, out p);
            if (p == pid) {
                var sb = new StringBuilder(512); GetWindowText(h, sb, 512); string t = sb.ToString();
                if (t.Contains("VB-Audio Matrix") || t.Contains("VBAudioMatrix")) { ShowWindow(h, 0); }
                else if (closeAbout && (t.Contains("About") || t.Contains("Registration"))) { PostMessage(h, 0x0010, IntPtr.Zero, IntPtr.Zero); }
            }
            return true;
        }, IntPtr.Zero);
    }
    public static void CloseAbout(uint pid) {
        EnumWindows((h, l) => {
            uint p; GetWindowThreadProcessId(h, out p);
            if (p == pid) {
                var sb = new StringBuilder(512); GetWindowText(h, sb, 512); string t = sb.ToString();
                if (t.Contains("About") || t.Contains("Registration")) { PostMessage(h, 0x0010, IntPtr.Zero, IntPtr.Zero); }
            }
            return true;
        }, IntPtr.Zero);
    }
    public static void HideMain(uint pid) {
        EnumWindows((h, l) => {
            uint p; GetWindowThreadProcessId(h, out p);
            if (p == pid) {
                var sb = new StringBuilder(512); GetWindowText(h, sb, 512); string t = sb.ToString();
                if (t.Contains("VB-Audio Matrix") || t.Contains("VBAudioMatrix")) { ShowWindow(h, 0); }
            }
            return true;
        }, IntPtr.Zero);
    }
    public static void CloseMain(uint pid) {
        EnumWindows((h, l) => {
            uint p; GetWindowThreadProcessId(h, out p);
            if (p == pid) {
                var sb = new StringBuilder(512); GetWindowText(h, sb, 512); string t = sb.ToString();
                if (t.Contains("VB-Audio Matrix") || t.Contains("VBAudioMatrix")) { PostMessage(h, 0x0010, IntPtr.Zero, IntPtr.Zero); }
            }
            return true;
        }, IntPtr.Zero);
    }
    public static bool HasAbout(uint pid) {
        bool found = false;
        EnumWindows((h, l) => {
            uint p; GetWindowThreadProcessId(h, out p);
            if (p == pid && IsWindowVisible(h)) {
                var sb = new StringBuilder(512); GetWindowText(h, sb, 512); string t = sb.ToString();
                if (t.Contains("About") || t.Contains("Registration")) { found = true; }
            }
            return true;
        }, IntPtr.Zero);
        return found;
    }
    public static bool HasVisibleWindow(uint pid) {
        bool found = false;
        EnumWindows((h, l) => {
            uint p; GetWindowThreadProcessId(h, out p);
            if (p == pid && IsWindowVisible(h)) { found = true; }
            return true;
        }, IntPtr.Zero);
        return found;
    }
}
"@
} catch {}

function Backup-UserState {
    if (Test-Path -LiteralPath $script:BackupMarker) { Write-Log 'backup already pending'; return }
    Ensure-DataDir
    if (Test-Path -LiteralPath $script:BackupDir) { Remove-Item -LiteralPath $script:BackupDir -Recurse -Force }
    New-Item -ItemType Directory -Force -Path $script:BackupDir | Out-Null
    foreach ($d in $script:SettingsDirs) {
        if (Test-Path -LiteralPath $d) {
            $name = Split-Path $d -Leaf
            Copy-Item -LiteralPath $d -Destination (Join-Path $script:BackupDir $name) -Recurse -Force
            Write-Log ('backup settings ' + $d)
        }
    }
    foreach ($k in $script:RegKeys) {
        $safe = ($k -replace '[^A-Za-z0-9]', '_')
        $regPath = Join-Path $script:BackupDir ($safe + '.reg')
        Invoke-Native 'reg.exe' @('export', $k, $regPath, '/y')
    }
    Set-Content -LiteralPath $script:BackupMarker -Value (Get-Date -Format 'o') -Encoding ASCII
}
function Restore-UserState {
    if (-not (Test-Path -LiteralPath $script:BackupMarker)) { return $false }
    foreach ($d in $script:SettingsDirs) {
        if (Test-Path -LiteralPath $d) { Remove-Item -LiteralPath $d -Recurse -Force -ErrorAction SilentlyContinue }
    }
    foreach ($d in $script:SettingsDirs) {
        $name = Split-Path $d -Leaf
        $src = Join-Path $script:BackupDir $name
        if (Test-Path -LiteralPath $src) { Copy-Item -LiteralPath $src -Destination $d -Recurse -Force; Write-Log ('restore settings ' + $d) }
    }
    foreach ($k in $script:RegKeys) {
        $safe = ($k -replace '[^A-Za-z0-9]', '_')
        $regPath = Join-Path $script:BackupDir ($safe + '.reg')
        if (Test-Path -LiteralPath $regPath) { Invoke-Native 'reg.exe' @('import', $regPath) }
    }
    Remove-Item -LiteralPath $script:BackupMarker -Force -ErrorAction SilentlyContinue
    Write-Log 'user state restored'
    return $true
}
function Get-SettingsFile([bool]$PreferCoconut) {
    $candidates = @(
        (Join-Path $script:Docs 'VBAudioMatrixCoconut\VBAudioMatrixCoconut_LastSettings.xml'),
        (Join-Path $script:Docs 'VBAudioMatrix\VBAudioMatrixCoconut_LastSettings.xml'),
        (Join-Path $script:Docs 'VBAudioMatrixCoconut\VBAudioMatrix_LastSettings.xml'),
        (Join-Path $script:Docs 'VBAudioMatrix\VBAudioMatrix_LastSettings.xml')
    )
    $existing = @($candidates | Where-Object { Test-Path -LiteralPath $_ } | ForEach-Object { Get-Item -LiteralPath $_ })
    if ($existing.Count -eq 0) { return $null }
    $coconut = @($existing | Where-Object { $_.FullName -match 'Coconut' })
    if ($PreferCoconut -and $coconut.Count -gt 0) { return ($coconut | Sort-Object LastWriteTime -Descending | Select-Object -First 1).FullName }
    if (-not $PreferCoconut) {
        $standard = @($existing | Where-Object { $_.FullName -notmatch 'Coconut' })
        if ($standard.Count -gt 0) { return ($standard | Sort-Object LastWriteTime -Descending | Select-Object -First 1).FullName }
    }
    return ($existing | Sort-Object LastWriteTime -Descending | Select-Object -First 1).FullName
}
function Ensure-Settings([string]$Exe, [bool]$PreferCoconut) {
    $f = Get-SettingsFile $PreferCoconut
    if ($f) { return $f }
    Write-Log 'no settings file; starting app once to create defaults'
    $p = Start-Process -FilePath $Exe -ArgumentList '-h' -PassThru
    Start-Sleep -Seconds 6
    if ($p -and -not $p.HasExited) { try { [NLMatrixVBWin]::HideOrClose([uint32]$p.Id, $true) } catch {}; Start-Sleep -Seconds 2 }
    $f = Get-SettingsFile $PreferCoconut
    if (-not $f) { throw 'VB-Matrix non ha creato il file di configurazione in Documenti\VBAudioMatrix. Avvia VB-Matrix una volta e riprova.' }
    return $f
}
function New-EngineConfig([string]$Exe, [bool]$PreferCoconut) {
    $settingsFile = Ensure-Settings $Exe $PreferCoconut
    [xml]$xml = Get-Content -LiteralPath $settingsFile -Raw
    $root = $xml.VBAudioMatrixSettings
    $dev = $root.VBAudioMatrixDeviceConfiguration
    if ($null -eq $dev) { throw 'File di configurazione VB-Matrix non valido (VBAudioMatrixDeviceConfiguration mancante).' }
    foreach ($n in @($dev.SelectNodes('AMDevice'))) { $dev.RemoveChild($n) | Out-Null }
    if ($dev.CLOCKSlot) { $dev.CLOCKSlot.SetAttribute('master', '1') }
    if ($dev.OptionTalkback) { $dev.OptionTalkback.SetAttribute('uniq', 'VAIO1') }
    if ($dev.OptionMonitor) { $dev.OptionMonitor.SetAttribute('uniq', 'VAIO1') }
    $vaioNodes = @($dev.SelectNodes('VAIOSlot'))
    if ($vaioNodes.Count -eq 0) { throw 'Nessuno slot VAIO nella configurazione VB-Matrix.' }
    $want = 1
    if ($Slots -gt 0) { $want = $Slots }
    elseif ($PreferCoconut) { $want = 8 }
    if ($want -gt $vaioNodes.Count) { $want = $vaioNodes.Count }
    for ($idx = 0; $idx -lt $vaioNodes.Count; $idx++) {
        if ($idx -lt $want) { $vaioNodes[$idx].SetAttribute('online', '1') } else { $vaioNodes[$idx].SetAttribute('online', '0') }
    }
    if ($want -gt $vaioNodes.Count) {
        $anchor = $vaioNodes[$vaioNodes.Count - 1]
        for ($i = $vaioNodes.Count + 1; $i -le $want; $i++) {
            $v = $xml.CreateElement('VAIOSlot')
            $v.SetAttribute('uniq', ('VAIO' + $i)); $v.SetAttribute('color', '0'); $v.SetAttribute('online', '1')
            $v.SetAttribute('name', ('Matrix VAIO ' + $i)); $v.SetAttribute('ODelayOn', '0'); $v.SetAttribute('ODelayMs', '0.00')
            $dev.InsertAfter($v, $anchor) | Out-Null
            $anchor = $v
        }
        $vaioNodes = @($dev.SelectNodes('VAIOSlot'))
    }
    $grid = $root.VBAudioMatrixGridConfiguration
    if ($null -eq $grid) { throw 'File di configurazione VB-Matrix non valido (VBAudioMatrixGridConfiguration mancante).' }
    foreach ($n in @($grid.SelectNodes('Point'))) { $grid.RemoveChild($n) | Out-Null }
    for ($idx = 0; $idx -lt $want; $idx++) {
        $v = $vaioNodes[$idx]
        $uid = $v.GetAttribute('uniq')
        for ($ch = 1; $ch -le 2; $ch++) {
            $p = $xml.CreateElement('Point')
            $p.SetAttribute('slotin', $uid); $p.SetAttribute('in', [string]$ch)
            $p.SetAttribute('slotout', $uid); $p.SetAttribute('out', [string]$ch)
            $p.SetAttribute('dBGain', '0.00'); $p.SetAttribute('mute', '0'); $p.SetAttribute('phase', '0')
            $grid.AppendChild($p) | Out-Null
        }
    }
    $vban = $root.VBANConfiguration
    if ($vban) {
        if ($vban.VBAN) { $vban.VBAN.SetAttribute('status', '0') }
        foreach ($c in @($vban.SelectNodes('VBANCommandIn'))) { $c.SetAttribute('status', '0') }
    }
    Ensure-DataDir
    $xml.Save($script:ConfigPath)
    Write-Log ('config generated from ' + $settingsFile + ' slots=' + $vaioNodes.Count + ' target=' + $script:ConfigPath)
    return $vaioNodes.Count
}
function Start-Engine {
    $exe = Get-AppExe
    if (-not $exe) { throw 'VB-Audio Matrix non installato. Esegui prima lo script di installazione VB-Audio.' }
    $isCoconut = ($exe -match 'Coconut')
    $existing = Get-AppProcess
    if ($existing) {
        if (Test-Path -LiteralPath $script:BackupMarker) {
            try { [NLMatrixVBWin]::HideOrClose([uint32]$existing.Id, $true) } catch {}
            Write-Log ('engine already running pid=' + $existing.Id)
            return 0
        }
        throw 'VB-Audio Matrix e gia in esecuzione. Chiudilo prima di avviare il motore NL Matrix.'
    }
    $slotCount = New-EngineConfig $exe $isCoconut
    Backup-UserState
    $p = Start-Process -FilePath $exe -ArgumentList ('-l"' + $script:ConfigPath + '"') -PassThru
    Start-Sleep -Seconds 6
    $proc = Get-Process -Id $p.Id -ErrorAction SilentlyContinue
    if (-not $proc) { throw 'VB-Audio Matrix si e chiuso durante l avvio del motore.' }
    $deadline = (Get-Date).AddSeconds(25)
    $quietSince = $null
    while ((Get-Date) -lt $deadline) {
        try { [NLMatrixVBWin]::CloseAbout([uint32]$p.Id) } catch {}
        Start-Sleep -Milliseconds 500
        $about = $false
        try { $about = [NLMatrixVBWin]::HasAbout([uint32]$p.Id) } catch {}
        if (-not $about) {
            if (-not $quietSince) { $quietSince = Get-Date }
            if (((Get-Date) - $quietSince).TotalSeconds -ge 3) { break }
        } else { $quietSince = $null }
    }
    try { [NLMatrixVBWin]::HideMain([uint32]$p.Id) } catch {}
    Start-Sleep -Seconds 2
    try { [NLMatrixVBWin]::HideMain([uint32]$p.Id) } catch {}
    Start-Sleep -Seconds 1
    Write-Log ('engine started pid=' + $p.Id + ' exe=' + $exe + ' slots=' + $slotCount + ' config=' + $script:ConfigPath)
    return 0
}
function Stop-Engine {
    $p = Get-AppProcess
    if ($p) {
        try { [NLMatrixVBWin]::CloseMain([uint32]$p.Id) } catch {}
        $deadline = (Get-Date).AddSeconds(5)
        while ((Get-Date) -lt $deadline -and (Get-Process -Id $p.Id -ErrorAction SilentlyContinue)) { Start-Sleep -Milliseconds 300 }
        $still = Get-Process -Id $p.Id -ErrorAction SilentlyContinue
        if ($still) { Invoke-Native 'taskkill.exe' @('/F', '/PID', [string]$p.Id); Start-Sleep -Seconds 2 }
        Write-Log ('engine stopped pid=' + $p.Id)
    }
    $restored = Restore-UserState
    return 0
}
function Show-Status {
    $exe = Get-AppExe
    $p = Get-AppProcess
    $lines = @()
    if ($exe) { $lines += ('VB-Matrix: ' + $exe); try { $lines += ('Versione: ' + (Get-Item -LiteralPath $exe).VersionInfo.FileVersion) } catch {} } else { $lines += 'VB-Matrix: NON INSTALLATO' }
    if ($p) { $lines += ('Motore: IN ESECUZIONE (PID ' + $p.Id + ')'); $visible = $false; try { $visible = [NLMatrixVBWin]::HasVisibleWindow([uint32]$p.Id) } catch {}; $lines += ('Finestra visibile: ' + $visible) } else { $lines += 'Motore: FERMO' }
    if (Test-Path -LiteralPath $script:ConfigPath) { $lines += ('Config motore: ' + $script:ConfigPath) }
    if (Test-Path -LiteralPath $script:BackupMarker) { $lines += 'Backup configurazione utente: presente (ripristino allo stop)' }
    $text = $lines -join [Environment]::NewLine
    Write-Log ('status: ' + ($lines -join ' | '))
    Show-Box $text
    return 0
}
try {
    switch ($Action) {
        'status' { $code = Show-Status }
        'configure' {
            $exe = Get-AppExe
            if (-not $exe) { throw 'VB-Audio Matrix non installato.' }
            $n = New-EngineConfig $exe ($exe -match 'Coconut')
            if (-not $Quiet) { Show-Box ('Configurazione motore VB-Matrix generata (' + $n + ' coppie VAIO).') }
            $code = 0
        }
        'start' { $code = Start-Engine }
        'stop' { $code = Stop-Engine }
        'restart' { [void](Stop-Engine); $code = Start-Engine }
    }
    exit $code
} catch {
    Write-Log ('ERROR: ' + $_.Exception.Message + ' line=' + $_.InvocationInfo.ScriptLineNumber)
    Show-Box ($_.Exception.Message) 'Error'
    exit 1
}
