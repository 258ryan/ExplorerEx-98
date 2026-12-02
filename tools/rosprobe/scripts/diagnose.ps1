# What the shell is doing: which Explorer runs, what turns the pointer busy, which
# programs start, errors, and the debug messages of the folder windows.
param([int]$Seconds = 45, [string]$Report = "$([Environment]::GetFolderPath('Desktop'))\win98-report.txt")
$ErrorActionPreference = 'Continue'
Add-Type @'
using System; using System.Text; using System.Runtime.InteropServices;
public static class Win98Diagnose {
    [StructLayout(LayoutKind.Sequential)] public struct Point { public int x, y; }
    [StructLayout(LayoutKind.Sequential)] struct CursorInfo { public int size, flags; public IntPtr cursor; public Point at; }
    [DllImport("user32.dll")] static extern bool GetCursorInfo(ref CursorInfo info);
    [DllImport("user32.dll")] static extern IntPtr LoadCursor(IntPtr module, IntPtr name);
    [DllImport("user32.dll")] static extern IntPtr WindowFromPoint(Point at);
    [DllImport("user32.dll")] static extern IntPtr GetAncestor(IntPtr w, int flags);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetClassName(IntPtr w, StringBuilder s, int n);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr w, out uint process);
    [DllImport("user32.dll")] static extern IntPtr GetShellWindow();
    [DllImport("kernel32.dll")] static extern IntPtr OpenProcess(int access, bool inherit, int process);
    [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);
    [DllImport("advapi32.dll")] static extern bool OpenProcessToken(IntPtr process, int access, out IntPtr token);
    [DllImport("advapi32.dll")] static extern bool GetTokenInformation(IntPtr token, int kind, out int value, int size, out int used);
    public static uint ShellProcess() { uint p = 0; GetWindowThreadProcessId(GetShellWindow(), out p); return p; }
    public static string Elevated(int process) {
        IntPtr h = OpenProcess(0x1000, false, process), token; int value, used;
        if (h == IntPtr.Zero) return "unknown";
        string answer = "unknown";
        if (OpenProcessToken(h, 8, out token)) {
            if (GetTokenInformation(token, 20, out value, 4, out used)) answer = value != 0 ? "yes" : "no";
            CloseHandle(token); }
        CloseHandle(h); return answer; }
    // "arrow", "busy" (hourglass), "starting" (arrow with hourglass) or "other"
    public static string Cursor(out string under) {
        under = ""; var info = new CursorInfo(); info.size = Marshal.SizeOf(typeof(CursorInfo));
        if (!GetCursorInfo(ref info)) return "unknown";
        IntPtr w = WindowFromPoint(info.at); uint p; GetWindowThreadProcessId(w, out p);
        var name = new StringBuilder(128); var top = new StringBuilder(128);
        GetClassName(w, name, 128); GetClassName(GetAncestor(w, 2), top, 128);
        under = top + " / " + name + " of process " + p;
        if (info.cursor == LoadCursor(IntPtr.Zero, (IntPtr)32512)) return "arrow";
        if (info.cursor == LoadCursor(IntPtr.Zero, (IntPtr)32514)) return "busy";
        if (info.cursor == LoadCursor(IntPtr.Zero, (IntPtr)32650)) return "starting";
        return "other"; }
}
'@

$out = New-Object System.Collections.Generic.List[string]
function Say($text) { $out.Add([string]$text); Write-Host $text }
function Value($key, $name) {
    $item = Get-ItemProperty -LiteralPath $key -ErrorAction SilentlyContinue
    if ($null -eq $item) { return '(no key)' }
    $v = $item.$name
    if ($null -eq $v) { '(not set)' } else { "$v" }
}

$admin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole('Administrators')
$os = Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion'
Say "Windows build $($os.CurrentBuild).$($os.UBR); this script runs as administrator: $admin"
Say "shell window belongs to process $([Win98Diagnose]::ShellProcess())"
foreach ($p in Get-Process explorer -ErrorAction SilentlyContinue) {
    $line = (Get-CimInstance Win32_Process -Filter "ProcessId=$($p.Id)").CommandLine
    Say "explorer $($p.Id), started $($p.StartTime), elevated $([Win98Diagnose]::Elevated($p.Id)): $line"
    $ours = $p.Modules | Where-Object { $_.FileName -match 'ExplorerEx|ExplorerFrame|win98ui|Win98Res|\\Windows\\dxgi' }
    Say "  loaded: $(($ours | ForEach-Object { $_.ModuleName }) -join ', ')"
}
foreach ($class in 'Folder', 'Directory', 'Drive') {
    $key = "HKCU:\Software\Classes\$class\shell\open\command"
    Say "$class open: command $(Value $key '(default)'), handler $(Value $key 'DelegateExecute')"
}
Say "web view wanted: $(Value 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced' 'WebView')"
Say "lockdown for explorer.exe: $(Value 'HKLM:\SOFTWARE\Microsoft\Internet Explorer\Main\FeatureControl\FEATURE_LOCALMACHINE_LOCKDOWN' 'explorer.exe')"

$messages = "$env:TEMP\win98-debug.txt"
$listener = $null
if (Test-Path "$PSScriptRoot\debuglog.exe") {
    $listener = Start-Process "$PSScriptRoot\debuglog.exe" -PassThru -NoNewWindow -RedirectStandardOutput $messages
}
$query = if ($admin) { 'SELECT * FROM Win32_ProcessStartTrace' } else {
    "SELECT * FROM __InstanceCreationEvent WITHIN 0.5 WHERE TargetInstance ISA 'Win32_Process'" }
Register-CimIndicationEvent -Query $query -SourceIdentifier win98start
Say ""
Say "Watching for $Seconds seconds. Rest the mouse where the pointer flashes, then open one folder."
$tally = @{}; $busyUnder = @{}; $changes = 0; $was = $false
$clock = [Diagnostics.Stopwatch]::StartNew()
while ($clock.Elapsed.TotalSeconds -lt $Seconds) {
    $under = ''
    $kind = [Win98Diagnose]::Cursor([ref]$under)
    $tally[$kind] = 1 + $tally[$kind]
    $now = $kind -eq 'busy' -or $kind -eq 'starting'
    if ($now -and -not $was) { $changes++; $busyUnder["$kind over $under"] = 1 + $busyUnder["$kind over $under"] }
    $was = $now
    Start-Sleep -Milliseconds 10
}
Say "pointer turned busy $changes times; samples: $(($tally.GetEnumerator() | ForEach-Object { "$($_.Key) $($_.Value)" }) -join ', ')"
$busyUnder.GetEnumerator() | Sort-Object Value -Descending | Select-Object -First 15 |
    ForEach-Object { Say "  $($_.Value) x $($_.Key)" }

Say ""
$starts = @(Get-Event -SourceIdentifier win98start -ErrorAction SilentlyContinue | ForEach-Object {
    $e = $_.SourceEventArgs.NewEvent
    if ($e.TargetInstance) { $n = $e.TargetInstance.Name; $id = $e.TargetInstance.ProcessId; $parent = $e.TargetInstance.ParentProcessId }
    else { $n = $e.ProcessName; $id = $e.ProcessID; $parent = $e.ParentProcessID }
    New-Object psobject -Property @{ Name = $n; Id = $id; Parent = $parent; At = $_.TimeGenerated.ToString('HH:mm:ss.f') }
})
Unregister-Event -SourceIdentifier win98start
Say "programs started while watching: $($starts.Count)"
$starts | Group-Object Name | Sort-Object Count -Descending | ForEach-Object { Say "  $($_.Count) x $($_.Name)" }
$starts | Select-Object -First 60 | ForEach-Object {
    $parent = (Get-Process -Id $_.Parent -ErrorAction SilentlyContinue).ProcessName
    Say "  $($_.At) $($_.Name) $($_.Id), started by $($_.Parent) $parent"
}
foreach ($p in Get-Process explorer -ErrorAction SilentlyContinue) { Say "explorer now: $($p.Id), started $($p.StartTime)" }

Say ""
Say "application errors in the last 30 minutes:"
Get-WinEvent -FilterHashtable @{ LogName = 'Application'; StartTime = (Get-Date).AddMinutes(-30); ProviderName = 'Application Error', 'Application Hang', 'Windows Error Reporting' } -ErrorAction SilentlyContinue |
    Select-Object -First 15 | ForEach-Object { Say "  $($_.TimeCreated.ToString('HH:mm:ss')) $($_.Id): $(($_.Message -split "`n" | Select-Object -First 8) -join ' | ')" }

Say ""
Say "debug messages of the shell while watching:"
if ($listener) {
    Stop-Process -Id $listener.Id -Force -ErrorAction SilentlyContinue
    Start-Sleep -Milliseconds 300
    Get-Content $messages -ErrorAction SilentlyContinue | Where-Object { $_ -match 'browseui|ExplorerEx|explorer\.exe' } |
        Select-Object -First 300 | ForEach-Object { Say "  $_" }
}
$out | Set-Content -LiteralPath $Report -Encoding UTF8
Write-Host ""
Write-Host "Saved: $Report"
