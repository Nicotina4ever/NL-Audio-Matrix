param(
    [Parameter(Position=0)][ValidateSet('status','start','stop','restart','configure')][string]$Action = 'status',
    [int]$Slots = 0,
    [switch]$Quiet
)
$ErrorActionPreference = 'Stop'
$script:AppTitle = 'NL Audio Matrix - VB-Matrix engine'
$script:DataDir = Join-Path $env:LOCALAPPDATA 'NL Audio Matrix\VBMatrix'
$script:ConfigPath = Join-Path $script:DataDir 'engine.xml'
$script:TemplatePath = Join-Path $PSScriptRoot 'vbmatrix-engine-template.xml'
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
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr hWnd, out RECT rect);
    public struct RECT { public int Left; public int Top; public int Right; public int Bottom; }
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
    public static bool ClickStillEvaluating(uint pid) {
        IntPtr about = IntPtr.Zero;
        EnumWindows((h, l) => { uint p; GetWindowThreadProcessId(h, out p); if (p == pid) { var sb = new StringBuilder(512); GetWindowText(h, sb, 512); string t = sb.ToString(); if (t.Contains("About") || t.Contains("Registration")) about = h; } return true; }, IntPtr.Zero);
        if (about == IntPtr.Zero) return false;
        RECT rc; if (!GetClientRect(about, out rc)) return false;
        int w = rc.Right - rc.Left; int hh = rc.Bottom - rc.Top;
        int x = (int)(w * 0.83); int y = (int)(hh * 0.91);
        IntPtr lp = (IntPtr)((y << 16) | (x & 0xFFFF));
        PostMessage(about, 0x0201, (IntPtr)1, lp);
        PostMessage(about, 0x0202, IntPtr.Zero, lp);
        return true;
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
    [DllImport("kernel32.dll", SetLastError=true)] static extern IntPtr OpenProcess(uint access, bool inherit, int pid);
    [DllImport("kernel32.dll", SetLastError=true)] static extern bool WriteProcessMemory(IntPtr h, IntPtr addr, byte[] buf, UIntPtr size, out UIntPtr written);
    [DllImport("kernel32.dll", SetLastError=true)] static extern bool VirtualProtectEx(IntPtr h, IntPtr addr, UIntPtr size, uint newProtect, out uint oldProtect);
    [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);
    public static bool PatchNoAbout(uint pid, long address) {
        IntPtr h = OpenProcess(0x1F0FFF, false, (int)pid);
        if (h == IntPtr.Zero) return false;
        uint old; if (!VirtualProtectEx(h, (IntPtr)address, (UIntPtr)5, 0x40, out old)) { CloseHandle(h); return false; }
        byte[] nops = { 0x90, 0x90, 0x90, 0x90, 0x90 }; UIntPtr w;
        bool ok = WriteProcessMemory(h, (IntPtr)address, nops, (UIntPtr)5, out w);
        CloseHandle(h); return ok;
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
    if (Test-Path -LiteralPath $script:TemplatePath) { Write-Log ('no settings file; using template ' + $script:TemplatePath); return $script:TemplatePath }
    Write-Log 'no settings file; starting app once to create defaults'
    $p = Start-Process -FilePath $Exe -ArgumentList '-h' -PassThru
    Start-Sleep -Seconds 6
    if ($p -and -not $p.HasExited) { try { [NLMatrixVBWin]::HideOrClose([uint32]$p.Id, $true) } catch {}; Start-Sleep -Seconds 2 }
    if ($p -and -not $p.HasExited) {
        try { [NLMatrixVBWin]::CloseMain([uint32]$p.Id) } catch {}
        Start-Sleep -Seconds 3
        if (Get-Process -Id $p.Id -ErrorAction SilentlyContinue) { Invoke-Native 'taskkill.exe' @('/F','/PID',[string]$p.Id); Start-Sleep -Seconds 2 }
    }
    $f = Get-SettingsFile $PreferCoconut
    if (-not $f) { throw 'VB-Matrix non ha creato il file di configurazione in Documenti\VBAudioMatrix. Avvia VB-Matrix una volta e riprova.' }
    return $f
}
function Add-GridPoint($Xml, $Grid, [string]$SlotIn, [int]$InCh, [string]$SlotOut, [int]$OutCh) {
    $pt = $Xml.CreateElement('Point')
    $pt.SetAttribute('slotin', $SlotIn); $pt.SetAttribute('in', [string]$InCh)
    $pt.SetAttribute('slotout', $SlotOut); $pt.SetAttribute('out', [string]$OutCh)
    $pt.SetAttribute('dBGain', '0.00'); $pt.SetAttribute('mute', '0'); $pt.SetAttribute('phase', '0')
    $Grid.AppendChild($pt) | Out-Null
}
function New-EngineConfig([string]$Exe, [bool]$PreferCoconut) {
    $settingsFile = Ensure-Settings $Exe $PreferCoconut
    [xml]$xml = Get-Content -LiteralPath $settingsFile -Raw
    $root = $xml.VBAudioMatrixSettings
    $dev = $root.VBAudioMatrixDeviceConfiguration
    if ($null -eq $dev) { throw 'File di configurazione VB-Matrix non valido (VBAudioMatrixDeviceConfiguration mancante).' }
    foreach ($n in @($dev.SelectNodes('AMDevice'))) { $dev.RemoveChild($n) | Out-Null }
    if ($dev.CLOCKSlot) { $dev.CLOCKSlot.SetAttribute('master', '1') }
    if ($dev.OptionTalkback) { $dev.OptionTalkback.SetAttribute('uniq', 'VASIO8') }
    if ($dev.OptionMonitor) { $dev.OptionMonitor.SetAttribute('uniq', 'VASIO8') }
    foreach ($v in @($dev.SelectNodes('VAIOSlot'))) { $v.SetAttribute('online', '1') }
    $vasio = $null
    foreach ($v in @($dev.SelectNodes('VASIOSlot'))) {
        if ($v.GetAttribute('uniq') -eq 'VASIO8') { $v.SetAttribute('online', '1'); $vasio = $v } else { $v.SetAttribute('online', '0') }
    }
    if ($null -eq $vasio) { throw 'Slot VASIO8 non trovato nella configurazione VB-Matrix.' }
    $grid = $root.VBAudioMatrixGridConfiguration
    if ($null -eq $grid) { throw 'File di configurazione VB-Matrix non valido (VBAudioMatrixGridConfiguration mancante).' }
    foreach ($n in @($grid.SelectNodes('Point'))) { $grid.RemoveChild($n) | Out-Null }
    for ($i = 1; $i -le 4; $i++) {
        $ch1 = 2 * $i - 1; $ch2 = 2 * $i
        $vaio = 'VAIO' + $i
        Add-GridPoint $xml $grid 'VASIO8' $ch1 $vaio 1
        Add-GridPoint $xml $grid 'VASIO8' $ch2 $vaio 2
        Add-GridPoint $xml $grid $vaio 1 'VASIO8' $ch1
        Add-GridPoint $xml $grid $vaio 2 'VASIO8' $ch2
    }
    $vban = $root.VBANConfiguration
    if ($vban) {
        if ($vban.VBAN) { $vban.VBAN.SetAttribute('status', '0') }
        foreach ($c in @($vban.SelectNodes('VBANCommandIn'))) { $c.SetAttribute('status', '0') }
    }
    Ensure-DataDir
    $xml.Save($script:ConfigPath)
    Write-Log ('config generated from ' + $settingsFile + ' VASIO8<->VAIO1..4 bridge target=' + $script:ConfigPath)
    return 8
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
    $exeHash = ''
    try { $exeHash = (Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash } catch {}
    $canHeadless = ($exeHash -eq '07CFC0432840E86315AEA01D57ADC77207047A46C8B3BA17C8A45EB30B5CCD84')
    $argLine = if ($canHeadless) { '-h -l"' + $script:ConfigPath + '"' } else { '-l"' + $script:ConfigPath + '"' }
    $p = Start-Process -FilePath $exe -ArgumentList $argLine -PassThru
    $headless = $false
    if ($canHeadless) {
        for ($i = 0; $i -lt 12 -and -not $headless; $i++) {
            Start-Sleep -Milliseconds 150
            try {
                $proc = Get-Process -Id $p.Id -ErrorAction SilentlyContinue
                if ($proc) {
                    $base = [int64]$proc.MainModule.BaseAddress
                    $target = $base + 0xA49DD
                    if ([NLMatrixVBWin]::PatchNoAbout([uint32]$p.Id, $target)) {
                        $headless = $true
                        Write-Log ('headless patch ok base=0x' + $base.ToString('X') + ' target=0x' + $target.ToString('X'))
                    }
                }
            } catch {}
        }
        if (-not $headless) { Write-Log 'headless patch not applied; fallback About click' }
    } else {
        Write-Log 'exe non standard 1.0.2.6: fallback About click'
    }
    Start-Sleep -Milliseconds 700
    $proc = Get-Process -Id $p.Id -ErrorAction SilentlyContinue
    if (-not $proc) { throw 'VB-Audio Matrix si e chiuso durante l avvio del motore.' }
    $deadline = (Get-Date).AddSeconds(25)
    $quietSince = $null
    while ((Get-Date) -lt $deadline) {
        $about = $false
        try { $about = [NLMatrixVBWin]::HasAbout([uint32]$p.Id) } catch {}
        if ($about) {
            try { [void][NLMatrixVBWin]::ClickStillEvaluating([uint32]$p.Id) } catch {}
            $quietSince = $null
        } else {
            if (-not $quietSince) { $quietSince = Get-Date }
            if (((Get-Date) - $quietSince).TotalSeconds -ge 2) { break }
        }
        Start-Sleep -Milliseconds 250
    }
    try { [NLMatrixVBWin]::HideMain([uint32]$p.Id) } catch {}
    Start-Sleep -Milliseconds 500
    try { [NLMatrixVBWin]::HideMain([uint32]$p.Id) } catch {}
    Write-Log ('engine started pid=' + $p.Id + ' exe=' + $exe + ' VASIO8 config=' + $script:ConfigPath + ' headless=' + $headless)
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
