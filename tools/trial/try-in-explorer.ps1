# Installs the built installer on this (throwaway build) machine with stand-in
# Windows 98 files, lets ExplorerEx run as its Explorer, and records what happens.
# -Quick: install, open two folders, look, and stop. For repeated tries.
param([Parameter(Mandatory)][string]$Work, [switch]$Quick)
. "$PSScriptRoot\desktop-probe.ps1"
$ErrorActionPreference = 'Continue'
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type @'
using System; using System.Text; using System.Collections.Generic; using System.Runtime.InteropServices;
public static class Windows98Probe {
    delegate bool Each(IntPtr window, IntPtr data);
    [DllImport("user32.dll")] static extern bool EnumWindows(Each each, IntPtr data);
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr window);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetClassName(IntPtr w, StringBuilder s, int n);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetWindowText(IntPtr w, StringBuilder s, int n);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr w, out uint process);
    [DllImport("user32.dll")] public static extern IntPtr GetShellWindow();
    [DllImport("user32.dll")] static extern bool ShowWindow(IntPtr w, int how);
    [DllImport("user32.dll")] static extern bool MoveWindow(IntPtr w, int x, int y, int width, int height, bool repaint);
    // Narrows and widens a window in steps, as dragging its edge does.
    public static void Drag(string windowClass) {
        IntPtr w = FindWindow(windowClass, null);
        if (w == IntPtr.Zero) return;
        foreach (int width in new[] { 700, 520, 380, 300, 420, 600, 800, 1000 }) {
            MoveWindow(w, 10, 60, width, 520, true); System.Threading.Thread.Sleep(600); } }
    delegate bool Child(IntPtr window, IntPtr data);
    [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr parent, Child each, IntPtr data);
    [DllImport("user32.dll")] static extern int GetDlgCtrlID(IntPtr w);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr SendMessageW(IntPtr w, int message, IntPtr wParam, string text);
    [DllImport("user32.dll", EntryPoint = "SendMessageW")] static extern IntPtr SendNumber(IntPtr w, int message, IntPtr wParam, IntPtr lParam);
    static IntPtr Inside(IntPtr parent, int id) {
        IntPtr found = IntPtr.Zero;
        EnumChildWindows(parent, (w, d) => { if (GetDlgCtrlID(w) == id) { found = w; return false; } return true; }, IntPtr.Zero);
        return found; }
    // Types a name into the Find window and presses Find Now.
    public static string Find(string name, int milliseconds) {
        IntPtr window = FindWindow("#32770", "Find: All Files");
        if (window == IntPtr.Zero) return "no Find window";
        SendMessageW(Inside(window, 14096), 0x000C, IntPtr.Zero, name);
        PostMessageW(Inside(window, 14080), 0x00F5, IntPtr.Zero, IntPtr.Zero);
        System.Threading.Thread.Sleep(milliseconds);
        IntPtr list = Inside(window, 14200);
        return "Find: " + (list == IntPtr.Zero ? "no result list" : SendNumber(list, 0x1004, IntPtr.Zero, IntPtr.Zero) + " results"); }
    [DllImport("user32.dll")] static extern IntPtr GetParent(IntPtr w);
    // Picks a list's item as the user would, in the window with this title.
    public static string Choose(string title, int id, int index) {
        IntPtr control = Inside(FindWindow("#32770", title), id);
        if (control == IntPtr.Zero) return "no control " + id;
        IntPtr items = SendNumber(control, 0x146, IntPtr.Zero, IntPtr.Zero);
        SendNumber(control, 0x14E, (IntPtr)index, IntPtr.Zero);
        SendNumber(GetParent(control), 0x111, (IntPtr)(0x10000 | id), control);
        return "list " + id + ": " + items + " items, chose " + index; }
    public static string Tick(string title, int id) {
        IntPtr control = Inside(FindWindow("#32770", title), id);
        if (control == IntPtr.Zero) return "no control " + id;
        PostMessageW(control, 0xF5, IntPtr.Zero, IntPtr.Zero);
        return "clicked " + id; }
    public static void Apply(string title) {
        IntPtr w = FindWindow("#32770", title);
        if (w != IntPtr.Zero) PostMessageW(w, 0x111, (IntPtr)0x3021, IntPtr.Zero); }
    [DllImport("user32.dll")] static extern bool SetForegroundWindow(IntPtr w);
    public static bool Focus(string windowClass, string title) {
        IntPtr w = FindWindow(windowClass, title);
        return w != IntPtr.Zero && SetForegroundWindow(w); }
    public static void Maximize(string windowClass) {
        IntPtr w = FindWindow(windowClass, null);
        if (w != IntPtr.Zero) ShowWindow(w, 3); }
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern bool PostMessageW(IntPtr w, int message, IntPtr wParam, IntPtr lParam);
    [DllImport("user32.dll")] static extern void mouse_event(uint flags, int x, int y, uint data, IntPtr extra);
    static void Click(int x, int y) {
        SetCursorPos(x - 2, y); System.Threading.Thread.Sleep(200);
        SetCursorPos(x, y); System.Threading.Thread.Sleep(300);
        mouse_event(2, 0, 0, 0, IntPtr.Zero); System.Threading.Thread.Sleep(80); mouse_event(4, 0, 0, 0, IntPtr.Zero); }
    // Clicks a point counted from the window's top left corner, as the user would.
    public static string ClickIn(string windowClass, int x, int y) {
        IntPtr w = FindWindow(windowClass, null); Rect r;
        if (w == IntPtr.Zero || !GetWindowRect(w, out r)) return "no " + windowClass + " window";
        SetForegroundWindow(w); System.Threading.Thread.Sleep(300);
        Click(r.left + x, r.top + y);
        return String.Format("clicked {0},{1}", r.left + x, r.top + y); }
    // Clicks the first name on a folder window's menu bar: the highest toolbar in
    // its rebar. Says whether a menu opened.
    public static string ClickMenuBar(string windowClass) {
        // ExplorerEx's window: the one in the shell's own process
        uint shell; GetWindowThreadProcessId(GetShellWindow(), out shell);
        IntPtr w = IntPtr.Zero;
        EnumWindows((c, d) => {
            StringBuilder name = new StringBuilder(64); GetClassName(c, name, 64); uint process;
            GetWindowThreadProcessId(c, out process);
            if (name.ToString() == windowClass && process == shell && IsWindowVisible(c)) { w = c; return false; }
            return true; }, IntPtr.Zero);
        if (w == IntPtr.Zero) return "no " + windowClass + " window of the shell's";
        IntPtr bar = IntPtr.Zero; Rect best = new Rect(); best.top = int.MaxValue;
        EnumChildWindows(w, (c, d) => {
            StringBuilder name = new StringBuilder(64); GetClassName(c, name, 64); Rect r;
            StringBuilder parent = new StringBuilder(64); GetClassName(GetParent(c), parent, 64);
            if (name.ToString() == "ToolbarWindow32" && parent.ToString() == "ReBarWindow32" &&
                IsWindowVisible(c) && GetWindowRect(c, out r) && r.top < best.top) { best = r; bar = c; }
            return true; }, IntPtr.Zero);
        if (bar == IntPtr.Zero) return "no menu bar";
        SetForegroundWindow(w); System.Threading.Thread.Sleep(300);
        int x = best.left + 14, y = (best.top + best.bottom) / 2;
        Click(x, y); System.Threading.Thread.Sleep(1500);
        IntPtr menu = FindWindow("#32768", null); Rect m;
        string opened = (menu != IntPtr.Zero && IsWindowVisible(menu) && GetWindowRect(menu, out m))
            ? String.Format("a menu opened at {0},{1}-{2},{3}", m.left, m.top, m.right, m.bottom) : "no menu opened";
        return String.Format("menu bar {0:X} {1},{2}-{3},{4}: clicked {5},{6}: {7}",
            bar.ToInt64(), best.left, best.top, best.right, best.bottom, x, y, opened); }
    // Says whether a menu is open, and where.
    public static string OpenMenu() {
        IntPtr menu = FindWindow("#32768", null); Rect m;
        return (menu != IntPtr.Zero && IsWindowVisible(menu) && GetWindowRect(menu, out m))
            ? String.Format("a menu is open at {0},{1}-{2},{3}", m.left, m.top, m.right, m.bottom) : "no menu is open"; }
    // Clicks the last item of the menu that is open.
    public static string ClickLastMenuItem() {
        IntPtr menu = FindWindow("#32768", null); Rect r;
        if (menu == IntPtr.Zero || !IsWindowVisible(menu) || !GetWindowRect(menu, out r)) return "no menu is open";
        Click(r.left + 60, r.bottom - 12);
        return String.Format("menu {0},{1}-{2},{3}: clicked its last item", r.left, r.top, r.right, r.bottom); }
    [DllImport("user32.dll", CharSet = CharSet.Unicode, EntryPoint = "SendMessageTimeoutW")]
    static extern IntPtr Tell(IntPtr w, int message, IntPtr wParam, string text, int flags, int wait, out IntPtr result);
    public static void SettingsChanged() { IntPtr r; Tell((IntPtr)0xffff, 0x1A, IntPtr.Zero, "ShellState", 2, 1000, out r); }
    // A click on a bare point of the screen: button 1 left, 2 right.
    public static void ClickScreen(int x, int y, int button) {
        SetCursorPos(x - 2, y); System.Threading.Thread.Sleep(200);
        SetCursorPos(x, y); System.Threading.Thread.Sleep(300);
        mouse_event(button == 1 ? 2u : 8u, 0, 0, 0, IntPtr.Zero); System.Threading.Thread.Sleep(80);
        mouse_event(button == 1 ? 4u : 16u, 0, 0, 0, IntPtr.Zero); }
    [DllImport("user32.dll")] static extern void keybd_event(byte key, byte scan, uint flags, IntPtr extra);
    public static void WindowsKeyAnd(byte key) {
        keybd_event(0x5B, 0, 0, IntPtr.Zero); keybd_event(key, 0, 0, IntPtr.Zero); System.Threading.Thread.Sleep(50);
        keybd_event(key, 0, 2, IntPtr.Zero); keybd_event(0x5B, 0, 2, IntPtr.Zero); }
    [DllImport("user32.dll", CharSet = CharSet.Unicode, EntryPoint = "GetClassNameW")]
    static extern int ClassOf(IntPtr w, System.Text.StringBuilder name, int length);
    // Every window inside one, with where it is.
    public static string[] Tree(string windowClass) {
        var lines = new System.Collections.Generic.List<string>();
        EnumChildWindows(FindWindow(windowClass, null), (w, d) => {
            var name = new System.Text.StringBuilder(64); ClassOf(w, name, 64); Rect r; GetWindowRect(w, out r);
            lines.Add(String.Format("  {0} {1},{2}-{3},{4} {5}", name, r.left, r.top, r.right, r.bottom,
                                    IsWindowVisible(w) ? "" : "hidden"));
            return true; }, IntPtr.Zero);
        return lines.ToArray(); }
    // TRUE while a name is being edited in place in a folder window's list.
    public static bool Editing(string windowClass) {
        bool editing = false;
        EnumChildWindows(FindWindow(windowClass, null), (w, d) => {
            var name = new System.Text.StringBuilder(64); ClassOf(w, name, 64);
            if (name.ToString() == "SysListView32" && SendNumber(w, 0x1018, IntPtr.Zero, IntPtr.Zero) != IntPtr.Zero)
                editing = true;
            return true; }, IntPtr.Zero);
        return editing; }
    public static void DragScreen(int x, int y, int toX, int toY) {
        SetCursorPos(x - 2, y); System.Threading.Thread.Sleep(200);
        SetCursorPos(x, y); System.Threading.Thread.Sleep(300);
        mouse_event(2, 0, 0, 0, IntPtr.Zero); System.Threading.Thread.Sleep(100);
        for (int i = 1; i <= 10; i++) {
            MoveInput(x + (toX - x) * i / 10, y + (toY - y) * i / 10); System.Threading.Thread.Sleep(60); }
        mouse_event(4, 0, 0, 0, IntPtr.Zero); }
    [DllImport("user32.dll")] static extern int GetSystemMetrics(int index);
    // Moves the pointer as the mouse would: SetCursorPos alone reaches no page.
    static void MoveInput(int x, int y) {
        mouse_event(0x8001, x * 65535 / (GetSystemMetrics(0) - 1), y * 65535 / (GetSystemMetrics(1) - 1),
                    0, IntPtr.Zero); }
    public static void CloseTitled(string title) {
        IntPtr w = FindWindow(null, title);
        if (w != IntPtr.Zero) PostMessageW(w, 0x10, IntPtr.Zero, IntPtr.Zero); }
    public static void Close(string windowClass) {
        IntPtr w = FindWindow(windowClass, null);
        if (w != IntPtr.Zero) PostMessageW(w, 0x10, IntPtr.Zero, IntPtr.Zero); }
    public static void Command(string windowClass, int id) {
        IntPtr w = FindWindow(windowClass, null);
        if (w != IntPtr.Zero) PostMessageW(w, 0x111, (IntPtr)id, IntPtr.Zero); }
    // How many items a folder window's list holds, how many are picked, and the first in view.
    public static string ListState(string title) {
        IntPtr list = IntPtr.Zero;
        EnumChildWindows(FindWindow("CabinetWClass", title), (w, d) => {
            var name = new System.Text.StringBuilder(64); ClassOf(w, name, 64);
            if (name.ToString() == "SysListView32") { list = w; return false; }
            return true; }, IntPtr.Zero);
        if (list == IntPtr.Zero) return "no list in " + title;
        return String.Format("items {0}, selected {1}, first in view {2}",
            SendNumber(list, 0x1004, IntPtr.Zero, IntPtr.Zero), SendNumber(list, 0x1032, IntPtr.Zero, IntPtr.Zero),
            SendNumber(list, 0x1027, IntPtr.Zero, IntPtr.Zero)); }
    [DllImport("shell32.dll", CharSet = CharSet.Unicode)] static extern void SHChangeNotify(int what, uint flags, string path, IntPtr more);
    // Tells the shell a folder's contents changed, without saying how.
    public static void FolderChanged(string path) { SHChangeNotify(0x1000, 0x1005, path, IntPtr.Zero); }
    // Clicks a tree's visible row, counting from the top, on its name.
    public static string ClickTreeRow(string title, int id, int row) {
        IntPtr tree = Inside(FindWindow("#32770", title), id);
        if (tree == IntPtr.Zero) return "no tree " + id;
        Rect r; GetWindowRect(tree, out r);
        int height = (int)SendNumber(tree, 0x111C, IntPtr.Zero, IntPtr.Zero);
        int x = r.left + 90, y = r.top + 2 + height * row + height / 2;
        ClickScreen(x, y, 1);
        return String.Format("clicked row {0} at {1},{2}", row, x, y); }
    public static void Ok(string title) {
        IntPtr w = FindWindow("#32770", title);
        if (w != IntPtr.Zero) PostMessageW(w, 0x111, (IntPtr)1, IntPtr.Zero); }
    [DllImport("shell32.dll", CharSet = CharSet.Unicode)] static extern IntPtr ILCreateFromPathW(string path);
    [DllImport("shell32.dll")] static extern int SHOpenFolderAndSelectItems(IntPtr pidl, uint count, IntPtr items, uint flags);
    [DllImport("ole32.dll")] static extern int CoInitializeEx(IntPtr reserved, int model);
    // What programs call for "Show in folder".
    public static string ShowInFolder(string path) {
        int hr = -1;
        var thread = new System.Threading.Thread(() => {
            CoInitializeEx(IntPtr.Zero, 2);
            hr = SHOpenFolderAndSelectItems(ILCreateFromPathW(path), 0, IntPtr.Zero, 0);
            System.Threading.Thread.Sleep(8000); });
        thread.SetApartmentState(System.Threading.ApartmentState.STA);
        thread.Start(); thread.Join();
        return String.Format("SHOpenFolderAndSelectItems({0}) = 0x{1:X8}", path, hr); }
    public static List<string> List() {
        var found = new List<string>();
        EnumWindows((w, d) => {
            if (!IsWindowVisible(w)) return true;
            var name = new StringBuilder(128); var title = new StringBuilder(200); uint p;
            GetClassName(w, name, 128); GetWindowText(w, title, 200); GetWindowThreadProcessId(w, out p);
            found.Add(String.Format("  {0} \"{1}\" process {2}", name, title, p));
            return true; }, IntPtr.Zero);
        return found; }
    [StructLayout(LayoutKind.Sequential)] struct Rect { public int left, top, right, bottom; }
    [StructLayout(LayoutKind.Sequential)] struct CursorInfo { public int size, flags; public IntPtr cursor; public int x, y; }
    [DllImport("user32.dll")] static extern bool GetCursorInfo(ref CursorInfo info);
    [DllImport("user32.dll")] static extern IntPtr LoadCursor(IntPtr module, IntPtr name);
    [DllImport("user32.dll")] static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr w, out Rect r);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr FindWindow(string name, string title);
    // Rests the mouse over a window and counts how often the pointer turns busy.
    public static string Watch(string windowClass, int milliseconds) {
        IntPtr window = FindWindow(windowClass, null); Rect r;
        if (window == IntPtr.Zero || !GetWindowRect(window, out r)) return "no " + windowClass + " window";
        IntPtr wait = LoadCursor(IntPtr.Zero, (IntPtr)32514), starting = LoadCursor(IntPtr.Zero, (IntPtr)32650);
        int x = r.left + (r.right - r.left) * 3 / 4, y = r.top + (r.bottom - r.top) * 3 / 4;
        int samples = 0, busy = 0, times = 0, step = 0; bool was = false;
        var clock = System.Diagnostics.Stopwatch.StartNew(); long moved = -1000;
        while (clock.ElapsedMilliseconds < milliseconds) {
            if (clock.ElapsedMilliseconds - moved >= 100) { SetCursorPos(x + (step++ & 3), y); moved = clock.ElapsedMilliseconds; }
            var info = new CursorInfo(); info.size = Marshal.SizeOf(typeof(CursorInfo));
            if (GetCursorInfo(ref info)) {
                bool now = info.cursor == wait || info.cursor == starting; samples++;
                if (now) busy++; if (now && !was) times++; was = now; }
            System.Threading.Thread.Sleep(1); }
        return String.Format("over {0}: pointer turned busy {1} times ({2} of {3} samples)", windowClass, times, busy, samples); }
    public static uint ShellProcess() { uint p = 0; GetWindowThreadProcessId(GetShellWindow(), out p); return p; }
}
'@
$log = "$Work\log"
New-Item -ItemType Directory -Force $log | Out-Null

function Shot($name) {
    $b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
    $i = New-Object System.Drawing.Bitmap $b.Width, $b.Height
    $g = [System.Drawing.Graphics]::FromImage($i)
    $g.CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size)
    $i.Save("$log\$name.png"); $g.Dispose(); $i.Dispose()
}
function State($when) {
    "===== $when"
    "shell window belongs to process $([Windows98Probe]::ShellProcess())"
    Get-CimInstance Win32_Process -Filter "Name='explorer.exe'" |
        ForEach-Object { "  explorer $($_.ProcessId) started $($_.CreationDate.ToString('HH:mm:ss')) : $($_.CommandLine)" }
    foreach ($p in Get-Process explorer -ErrorAction SilentlyContinue) {
        $ours = $p.Modules | Where-Object { $_.FileName -match 'ExplorerEx|ExplorerFrame|win98ui|Win98Res|\\Windows\\dxgi' }
        "  modules of $($p.Id): $(($ours | ForEach-Object { $_.ModuleName }) -join ', ')"
        "  processor seconds of $($p.Id): $([math]::Round($p.CPU, 2))"
    }
    [Windows98Probe]::List() | Where-Object { $_ -match 'Progman|WorkerW|Shell_TrayWnd|CabinetWClass|ExploreWClass|#32770' }
    Shot $when
}
# Which of the shell's threads is using the processor, and what it is doing.
function Threads($when) {
    "--- threads of the shell, $when"
    $cdb = "${env:ProgramFiles(x86)}\Windows Kits\10\Debuggers\x64\cdb.exe"
    if (-not (Test-Path $cdb)) { "  cdb.exe is not on this machine"; return }
    $symbols = "srv*$Work\sym*https://msdl.microsoft.com/download/symbols;$Work\names"
    $shell = [Windows98Probe]::ShellProcess()
    & $cdb -pv -p $shell -y $symbols -c "!runaway 7; ~*kn 80; qd" 2>&1 | Out-File "$log\threads-$when.txt"
    $report = Get-Content "$log\threads-$when.txt"
    $start = ($report | Select-String 'User Mode Time' | Select-Object -First 1).LineNumber
    if ($start) { $report[($start - 1)..($start + 5)] }
    # the stacks of the busiest threads
    $busy = $report | Select-String '^\s+(\d+):[0-9a-f]+\s+\d+ days' | Select-Object -First 3 |
        ForEach-Object { $_.Matches[0].Groups[1].Value }
    foreach ($thread in $busy) {
        $at = ($report | Select-String "^[.#\s]*$thread\s+Id:" | Select-Object -First 1).LineNumber
        if ($at) { $report[($at - 1)..($at + 90)] }
    }
}
# Where Explorer stopped, from the dumps Windows saved of it.
function Crashes {
    $cdb = "${env:ProgramFiles(x86)}\Windows Kits\10\Debuggers\x64\cdb.exe"
    $symbols = "srv*$Work\sym*https://msdl.microsoft.com/download/symbols;$Work\names"
    $dumps = @(Get-ChildItem "$log\dumps\*.dmp" -ErrorAction SilentlyContinue | Sort-Object LastWriteTime)
    "===== crash dumps: $($dumps.Count)"
    if ($dumps.Count -and (Test-Path $cdb)) {
        $report = & $cdb -z $dumps[0].FullName -y $symbols -c ".ecxr; kn 40; q" 2>&1
        $at = ($report | Select-String 'Child-SP' | Select-Object -Last 1).LineNumber
        if ($at) { $report[($at - 1)..($at + 40)] } else { $report | Select-Object -Last 40 }
    }
}
function FinalReport {
Crashes
"===== registrations"
(Get-ItemProperty 'HKCU:\Software\Classes\Folder\shell\open\command' -ErrorAction SilentlyContinue).DelegateExecute
"===== application errors since the start"
Get-WinEvent -FilterHashtable @{ LogName = 'Application'; StartTime = $begin; ProviderName = 'Application Error', 'Application Hang', 'Windows Error Reporting' } -ErrorAction SilentlyContinue |
    Select-Object -First 20 | ForEach-Object { "  $($_.TimeCreated.ToString('HH:mm:ss')) $($_.Id): $(($_.Message -split "`n" | Select-Object -First 8) -join ' | ')" }
"===== all processes started"
Starts $begin
"===== debug output (ours and the shell's, grouped)"
Stop-Process -Id $listener.Id -Force
$lines = Get-Content "$log\debug.txt" -ErrorAction SilentlyContinue |
    Where-Object { $_ -match 'browseui|ExplorerEx|ExplorerFrame|win98ui|explorer\.exe' }
$lines | ForEach-Object { $_ -replace '^\S+ ', '' -replace '\(\d+\)', '' } | Group-Object |
    Sort-Object Count -Descending | Select-Object -First 80 | ForEach-Object { "  $($_.Count) x $($_.Name)" }
}
function Starts($since) {
    $events = Get-Event -SourceIdentifier started -ErrorAction SilentlyContinue |
        Where-Object { $_.TimeGenerated -ge $since }
    "  processes started: $(@($events).Count)"
    $events | Group-Object { $_.SourceEventArgs.NewEvent.ProcessName } |
        Sort-Object Count -Descending | ForEach-Object { "    $($_.Count) x $($_.Name)" }
}
function Idle($seconds, $when) {
    $since = Get-Date
    Start-Sleep $seconds
    "--- $seconds idle seconds $when"
    Starts $since
}

"Windows $([Environment]::OSVersion.Version), session $((Get-Process -Id $PID).SessionId)"
"lockdown setting for explorer.exe:"
foreach ($root in 'HKLM:', 'HKCU:') {
    $k = "$root\SOFTWARE\Microsoft\Internet Explorer\Main\FeatureControl\FEATURE_LOCALMACHINE_LOCKDOWN"
    "  $root $((Get-ItemProperty $k -ErrorAction SilentlyContinue).'explorer.exe')"
}
$listener = Start-Process "$Work\debuglog.exe" -PassThru -NoNewWindow -RedirectStandardOutput "$log\debug.txt"
Register-CimIndicationEvent -ClassName Win32_ProcessStartTrace -SourceIdentifier started
$begin = Get-Date
State 'before'
DesktopWindows "Windows' own"

# Where Windows' own shell keeps desktop and folder window state, so ExplorerEx
# writes the same places: a folder opened, moved and closed in Windows' window.
$probe = Start-Process explorer.exe -ArgumentList 'C:\Windows' -PassThru
Start-Sleep 6
Add-Type -Namespace Probe -Name Win -MemberDefinition '[DllImport("user32.dll")] public static extern System.IntPtr FindWindow(string c, string t); [DllImport("user32.dll")] public static extern bool MoveWindow(System.IntPtr h, int x, int y, int w, int ht, bool r); [DllImport("user32.dll")] public static extern bool PostMessage(System.IntPtr h, uint m, System.IntPtr w, System.IntPtr l);'
$cab = [Probe.Win]::FindWindow('CabinetWClass', $null)
if ($cab -ne [IntPtr]::Zero) {
    [Probe.Win]::MoveWindow($cab, 40, 30, 700, 500, $true) | Out-Null
    Start-Sleep 2
    [Probe.Win]::PostMessage($cab, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null   # WM_CLOSE
    Start-Sleep 3
}
foreach ($key in 'HKCU\Software\Microsoft\Windows\Shell\Bags', 'HKCU\Software\Microsoft\Windows\Shell\BagMRU',
                 'HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\Streams',
                 'HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\CabinetState',
                 'HKCU\Software\Classes\Local Settings\Software\Microsoft\Windows\Shell\Bags') {
    $name = ($key -replace '[\\ ]', '_')
    reg export $key "$log\registry-$name.reg" /y 2>&1 | Out-Null
}

$dumps = 'HKLM:\SOFTWARE\Microsoft\Windows\Windows Error Reporting\LocalDumps\explorer.exe'
New-Item -Path $dumps -Force | Out-Null
New-Item -ItemType Directory -Force "$log\dumps" | Out-Null
Set-ItemProperty -Path $dumps -Name DumpFolder -Value "$log\dumps" -Type ExpandString
Set-ItemProperty -Path $dumps -Name DumpType -Value 1 -Type DWord
$setup = Start-Process "$Work\setup\ExplorerEx-Setup.exe" -ArgumentList '/S' -PassThru
if (-not $setup.WaitForExit(240000)) { "installer still running after four minutes"; $setup.Kill() }
else { "installer ended with $($setup.ExitCode)" }
Start-Sleep 20
$installed = "$env:ProgramFiles\ExplorerEx"
Get-ChildItem $installed -Recurse -Depth 1 | ForEach-Object { "  $($_.FullName.Substring($installed.Length))" }
State 'installed'
# Pictures of a window taken as fast as they can be, laid side by side, each
# marked with the milliseconds since the command was sent.
function Burst($name, $command) {
    $bounds = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
    $frames = @()
    $clock = [System.Diagnostics.Stopwatch]::StartNew()
    [Windows98Probe]::Command('CabinetWClass', $command)
    while ($clock.ElapsedMilliseconds -lt 1800 -and $frames.Count -lt 60) {
        $i = New-Object System.Drawing.Bitmap $bounds.Width, $bounds.Height
        $g = [System.Drawing.Graphics]::FromImage($i)
        $at = $clock.ElapsedMilliseconds
        $g.CopyFromScreen($bounds.Location, [System.Drawing.Point]::Empty, $bounds.Size)
        $g.Dispose()
        $frames += , @($at, $i)
        Start-Sleep -Milliseconds 15
    }
    # keep the frames that differ from the one before
    $kept = @(); $last = ''
    foreach ($f in $frames) {
        $sum = ''
        for ($y = 200; $y -lt 640; $y += 23) { for ($x = 150; $x -lt 890; $x += 31) { $sum += $f[1].GetPixel($x, $y).ToArgb().ToString('x') } }
        if ($sum -ne $last) { $kept += , $f; $last = $sum }
    }
    "  $name : $($frames.Count) pictures, changes at $(($kept | ForEach-Object { $_[0] }) -join ', ') ms"
    $show = @($kept | Select-Object -First 12)
    $sheet = New-Object System.Drawing.Bitmap 1536, ([math]::Ceiling($show.Count / 3) * 384)
    $g = [System.Drawing.Graphics]::FromImage($sheet)
    $font = New-Object System.Drawing.Font 'Arial', 18
    for ($n = 0; $n -lt $show.Count; $n++) {
        $x = ($n % 3) * 512; $y = [math]::Floor($n / 3) * 384
        $g.DrawImage($show[$n][1], $x, $y, 512, 384)
        $g.DrawString("$($show[$n][0]) ms", $font, [System.Drawing.Brushes]::Red, $x + 4, $y + 4)
    }
    $sheet.Save("$log\$name.png"); $g.Dispose(); $sheet.Dispose()
    foreach ($f in $frames) { $f[1].Dispose() }
}

function Settings($when) {
    "===== folder settings in the registry, $when"
    $explorer = 'Software\Microsoft\Windows\CurrentVersion\Explorer'
    foreach ($branch in 'Folder', 'Visual') {
        "  Advanced\$branch : $(@(Get-ChildItem "HKLM:\$explorer\Advanced\$branch" -Recurse -ErrorAction SilentlyContinue).Count) keys, text '$((Get-ItemProperty "HKLM:\$explorer\Advanced\$branch" -ErrorAction SilentlyContinue).Text)'"
    }
    $state = (Get-ItemProperty "HKCU:\$explorer" -ErrorAction SilentlyContinue).ShellState
    "  ShellState: $($state.Length) bytes, flags $(if ($state) { $state[4].ToString('x2') }) (98's web desktop bit is 40)"
    "  Windows' own list kept: $(Test-Path 'HKLM:\SOFTWARE\Win98Shell\Backup\Advanced\Folder')"
    $mru = (Get-ItemProperty "HKCU:\$explorer\StreamMRU" -ErrorAction SilentlyContinue).MRUListEx
    "  StreamMRU\MRUListEx: $(($mru | ForEach-Object { $_.ToString('x2') }) -join ' ')"
    Get-ChildItem "HKCU:\$explorer\Streams" -ErrorAction SilentlyContinue | ForEach-Object {
        "  Streams\$($_.PSChildName): $(($_.GetValueNames() | ForEach-Object { $_ }) -join ', ')"
        $view = $_.GetValue('ViewView2')
        if ($view -is [byte[]]) { "    ViewView2, $($view.Length) bytes: $(($view | Select-Object -First 48 | ForEach-Object { $_.ToString('x2') }) -join ' ')" } }
}
if ($Quick) {
    Settings 'after installing'
    "===== quick try: a folder and My Computer"
    "--- the history folder as Windows binds it"
    $shellApp = New-Object -ComObject Shell.Application
    $path = [Environment]::GetFolderPath('History')
    "  path $path"
    "  attributes $((Get-Item -Force $path).Attributes)"
    Get-Content -Force "$path\desktop.ini" -ErrorAction SilentlyContinue | ForEach-Object { "  desktop.ini: $_" }
    foreach ($name in 34, 'shell:history', 'shell:::{FF393560-C2A7-11CF-BFF4-444553540000}', $path) {
        $space = $shellApp.NameSpace($name)
        if ($space) { "  $name -> '$($space.Title)' path '$($space.Self.Path)': $(($space.Items() | ForEach-Object { $_.Name }) -join ', ')" }
        else { "  $name -> nothing" }
    }
    Start-Process cmd.exe -ArgumentList '/c start "" "C:\Windows"'
    Start-Sleep 8
    State 'folder'
    "  focused: $([Windows98Probe]::Focus('CabinetWClass', 'Windows'))"
    [System.Windows.Forms.SendKeys]::SendWait('{HOME}')
    Start-Sleep 4
    State 'selected'
    "===== a picture's preview in the web view"
    New-Item -ItemType Directory -Force C:\win98pics | Out-Null
    $drawn = New-Object System.Drawing.Bitmap 400, 250
    $pen = [System.Drawing.Graphics]::FromImage($drawn)
    $pen.Clear([System.Drawing.Color]::DarkOrange); $pen.FillEllipse([System.Drawing.Brushes]::Navy, 80, 40, 240, 170); $pen.Dispose()
    $drawn.Save('C:\win98pics\sample.jpg', [System.Drawing.Imaging.ImageFormat]::Jpeg); $drawn.Dispose()
    Start-Process cmd.exe -ArgumentList '/c start "" "C:\win98pics"'
    Start-Sleep 6
    "  focused: $([Windows98Probe]::Focus('CabinetWClass', 'win98pics'))"
    [System.Windows.Forms.SendKeys]::SendWait('{HOME}')
    Start-Sleep 5
    State 'preview'
    [Windows98Probe]::Close('CabinetWClass')
    Start-Sleep 2
    "===== what is on screen while a folder opens"
    Burst 'opening' 0xA022
    Start-Sleep 3
    Burst 'going-back' 0xA121
    Start-Sleep 3
    foreach ($bar in @{ name = 'search'; id = 0xA231 }, @{ name = 'favorites'; id = 0xA232 },
                     @{ name = 'history'; id = 0xA233 }, @{ name = 'folders'; id = 0xA235 }) {
        "===== the $($bar.name) bar"
        [Windows98Probe]::Command('CabinetWClass', $bar.id)
        Start-Sleep 5
        State "bar-$($bar.name)"
    }
    [Windows98Probe]::Command('CabinetWClass', 0xA235)
    Start-Sleep 3
    "===== Folder Options clicked in the View menu, with the mouse"
    "  View: $([Windows98Probe]::ClickIn('CabinetWClass', 106, 40))"
    Start-Sleep 3
    State 'viewmenu'
    "  $([Windows98Probe]::ClickLastMenuItem())"
    Start-Sleep 6
    State 'folderoptions'
    "  focused: $([Windows98Probe]::Focus('#32770', 'Folder Options'))"
    foreach ($page in 'view', 'filetypes') {
        [System.Windows.Forms.SendKeys]::SendWait('^{TAB}')
        Start-Sleep 4
        State "folderoptions-$page"
    }
    [System.Windows.Forms.SendKeys]::SendWait('{ESC}')
    Start-Sleep 2
    Start-Process cmd.exe -ArgumentList '/c start "" "::{20D04FE0-3AEA-1069-A2D8-08002B30309D}"'
    Start-Sleep 8
    State 'mycomputer'
    [Windows98Probe]::Watch('CabinetWClass', 4000)
    "===== Find, as Start, Find, Files or Folders asks for it"
    (New-Object -ComObject Shell.Application).FindFiles()
    Start-Sleep 5
    State 'find'
    [Windows98Probe]::Find('C:\Windows\notepad*', 12000)
    State 'found'
    if (Get-Command Threads -ErrorAction SilentlyContinue) { Threads 'quick' }
    (New-Object -ComObject Shell.Application).MinimizeAll()
    Start-Sleep 3
    State 'desktop'
    [Windows98Probe]::Close('CabinetWClass')
    Start-Sleep 3
    Settings 'after the windows were used'
    "===== a folder left in Details is found in Details again"
    Start-Process cmd.exe -ArgumentList '/c start "" "C:\Users"'
    Start-Sleep 6
    [Windows98Probe]::Command('CabinetWClass', 0x702C)
    Start-Sleep 2
    [Windows98Probe]::Close('CabinetWClass')
    Start-Sleep 2
    Start-Process cmd.exe -ArgumentList '/c start "" "C:\Users"'
    Start-Sleep 6
    State 'reopened'
    [Windows98Probe]::Close('CabinetWClass')
    Start-Sleep 2
    Settings 'after leaving a folder in Details'
    "===== the right-click menu's commands"
    $menus = 'C:\win98menu'
    Remove-Item $menus -Recurse -Force -ErrorAction SilentlyContinue
    New-Item -ItemType Directory "$menus\subfolder" | Out-Null
    'text' | Set-Content "$menus\alpha.txt"
    Start-Process cmd.exe -ArgumentList "/c start `"`" `"$menus`""
    Start-Sleep 6
    function Keys($keys, $wait = 2) { [System.Windows.Forms.SendKeys]::SendWait($keys); Start-Sleep $wait }
    function Have { "    now: $((Get-ChildItem $menus -Name) -join ', ')" }
    # picks a file by typing the start of its name, then a letter from its menu
    function Chosen($start, $letter) {
        "  focused: $([Windows98Probe]::Focus('CabinetWClass', 'win98menu'))"
        Keys '{ESC}' 1; Keys '{HOME}' 1; Keys $start 1
        Keys '+{F10}'; Keys $letter 3 }
    "--- Rename, from the item's menu"
    Chosen 'alpha' 'm'
    "  editing a name: $([Windows98Probe]::Editing('CabinetWClass'))"
    State 'menu-rename'
    Keys 'bravo{ENTER}' 3
    Have
    "--- Rename, with F2"
    "  focused: $([Windows98Probe]::Focus('CabinetWClass', 'win98menu'))"
    Keys '{ESC}' 1; Keys '{HOME}' 1; Keys 'bravo' 1; Keys '{F2}'
    "  editing a name: $([Windows98Probe]::Editing('CabinetWClass'))"
    Keys 'charlie{ENTER}' 3
    Have
    "--- Rename, from the window's File menu"
    Keys '{HOME}' 1; Keys 'charlie' 1
    [Windows98Probe]::Command('CabinetWClass', 0x7012)
    Start-Sleep 2
    "  editing a name: $([Windows98Probe]::Editing('CabinetWClass'))"
    Keys 'delta{ENTER}' 3
    Have
    "--- Copy, then Ctrl+V"
    Chosen 'delta' 'c'
    Keys '^v' 4
    Have
    "--- Create Shortcut"
    Chosen 'delta.txt' 's'
    Have
    "--- Cut, then Ctrl+V inside the subfolder"
    "  focused: $([Windows98Probe]::Focus('CabinetWClass', 'win98menu'))"
    Keys '{ESC}' 1; Keys '{HOME}' 1; Keys 'delta - C' 1; Keys '^x' 2
    Chosen 'subfolder' 'o'
    Keys '^v' 4
    "    in subfolder: $((Get-ChildItem "$menus\subfolder" -Name) -join ', ')"
    Have
    "--- Ctrl+Z puts it back"
    Keys '^z' 5
    "    in subfolder: $((Get-ChildItem "$menus\subfolder" -Name) -join ', ')"
    Have
    Keys '{BACKSPACE}' 4
    "--- Properties"
    Chosen 'delta.txt' 'r'
    State 'menu-properties'
    Keys '{ESC}' 2
    "--- Delete, answering the question"
    Chosen 'delta - S' 'd'
    State 'menu-delete'
    Keys 'y' 3
    Have
    "--- Delete key"
    "  focused: $([Windows98Probe]::Focus('CabinetWClass', 'win98menu'))"
    Keys '{HOME}' 1; Keys 'delta' 1; Keys '{DEL}' 3; Keys 'y' 3
    Have
    "--- New, Folder, from the window's background"
    "  clicked: $([Windows98Probe]::ClickIn('CabinetWClass', 520, 330))"
    Start-Sleep 1
    Keys '+{F10}'; Keys 'w' 2; Keys 'f' 4
    "  editing a name: $([Windows98Probe]::Editing('CabinetWClass'))"
    State 'menu-new'
    Keys 'echo{ENTER}' 3
    Have
    "--- Ctrl+Z"
    Keys '^z' 4
    Have
    "--- Open With and Send To appear"
    Chosen 'subfolder' ''
    State 'menu-folder'
    Keys '{ESC}' 1
    "--- Open"
    Chosen 'subfolder' 'o'
    State 'menu-open'
    [Windows98Probe]::Close('CabinetWClass')
    Start-Sleep 2
    "===== a folder that changes, and the hidden files setting"
    $h = 'C:\win98list'
    Remove-Item $h -Recurse -Force -ErrorAction SilentlyContinue
    New-Item -ItemType Directory $h | Out-Null
    1..150 | ForEach-Object { 'x' | Set-Content ('{0}\file{1:D3}.txt' -f $h, $_) }
    'x' | Set-Content "$h\secret.txt"; attrib +h "$h\secret.txt"
    $advanced = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced'
    Set-ItemProperty $advanced Hidden 2 -Type DWord
    Start-Process cmd.exe -ArgumentList "/c start `"`" `"$h`""
    Start-Sleep 6
    [Windows98Probe]::Command('CabinetWClass', 0x702C)
    Start-Sleep 3
    "  focused: $([Windows98Probe]::Focus('CabinetWClass', 'win98list'))"
    Keys '{HOME}' 1; Keys '{DOWN 90}' 2
    "  before: $([Windows98Probe]::ListState('win98list'))"
    State 'list-before'
    'new' | Set-Content "$h\zz-new.txt"; Remove-Item "$h\file003.txt"; Add-Content "$h\file004.txt" ('y' * 4000)
    Start-Sleep 4
    "  one file added, one removed, one grown (150 items expected): $([Windows98Probe]::ListState('win98list'))"
    [Windows98Probe]::FolderChanged($h)
    Start-Sleep 4
    "  folder reported changed (same items, selection and place expected): $([Windows98Probe]::ListState('win98list'))"
    State 'list-after'
    foreach ($choice in 'Show all files', 'Do not show hidden files') {
        [Windows98Probe]::Command('CabinetWClass', 0xA123)
        Start-Sleep 4
        "  focused: $([Windows98Probe]::Focus('#32770', 'Folder Options'))"
        Keys '^{TAB}' 3
        # the stand-in list: a group, "Hidden files", then the two choices
        $row = if ($choice -eq 'Show all files') { 3 } else { 2 }
        "  $choice`: $([Windows98Probe]::ClickTreeRow('Folder Options', 30120, $row))"
        Start-Sleep 1
        State "choosing-$row"
        [Windows98Probe]::Ok('Folder Options')
        Start-Sleep 6
        "  Hidden is now $((Get-ItemProperty $advanced).Hidden): $([Windows98Probe]::ListState('win98list'))"
        State "hidden-$(($choice -split ' ')[0])"
    }
    [Windows98Probe]::Close('CabinetWClass')
    Start-Sleep 2
    (New-Object -ComObject Shell.Application).MinimizeAll()
    # nothing over the places the pointer is going to
    foreach ($title in 'Find: Files named notepad*', 'System Properties', 'Performance Options') {
        [Windows98Probe]::CloseTitled($title); Start-Sleep 2 }
    [Windows98Probe]::Close('CabinetWClass')
    Start-Sleep 2
    "===== an Active Desktop item whose page keeps changing"
    $clock = "$Work\clock.htm"
    @'
<html><body style="margin:0; background:#ffffcc; font:20pt Verdana">Clock item<div id=t>-</div>
<a href="#" onclick="document.body.style.background='#ff8888'; return false">click me</a>
<script>var n=0; setInterval(function(){ document.getElementById('t').innerHTML='tick '+(++n); }, 500);</script>
</body></html>
'@ | Set-Content -Encoding ascii $clock
    $key = 'HKCU:\Software\Microsoft\Internet Explorer\Desktop\Components\0'
    New-Item $key -Force | Out-Null
    Set-ItemProperty $key Source $clock
    Set-ItemProperty $key FriendlyName 'Clock'
    Set-ItemProperty $key Flags 0x2000 -Type DWord
    $position = [byte[]]((44, 400, 120, 320, 200, 1000, 1, 1, 1, 0, 0) | ForEach-Object { [BitConverter]::GetBytes([int]$_) } | ForEach-Object { $_ })
    Set-ItemProperty $key Position $position -Type Binary
    [Windows98Probe]::SettingsChanged()
    Start-Sleep 8
    State 'item'
    Start-Sleep 4
    State 'item-later'
    $before = (Get-Process -Id ([Windows98Probe]::ShellProcess())).CPU
    Start-Sleep 20
    "  processor seconds of the shell in 20 seconds with a changing item: $([math]::Round((Get-Process -Id ([Windows98Probe]::ShellProcess())).CPU - $before, 2))"
    [Windows98Probe]::ClickScreen(440, 185, 1)
    Start-Sleep 3
    State 'item-clicked'
    # the desktop in front, as it is when the user works on it
    [Windows98Probe]::ClickScreen(900, 600, 1)
    Start-Sleep 1
    "--- dragging the item by its bar"
    [Windows98Probe]::DragScreen(500, 126, 620, 366)
    Start-Sleep 6
    State 'item-dragged'
    "  position now (left, top): $([BitConverter]::ToInt32((Get-ItemProperty $key).Position, 4)), $([BitConverter]::ToInt32((Get-ItemProperty $key).Position, 8))"
    "--- choosing icons by dragging on the bare desktop, over the page"
    [Windows98Probe]::DragScreen(260, 700, 10, 10)
    Start-Sleep 2
    State 'desktop-lasso'
    "===== the desktop's right-click menu"
    [Windows98Probe]::ClickScreen(820, 640, 2)
    Start-Sleep 3
    State 'desktop-menu'
    [System.Windows.Forms.SendKeys]::SendWait('{ESC}')
    Start-Sleep 1
    "===== Run, from Windows+R"
    [Windows98Probe]::WindowsKeyAnd(0x52)
    Start-Sleep 4
    State 'run'
    [System.Windows.Forms.SendKeys]::SendWait('{ESC}')
    Start-Sleep 1
    "===== Shut Down, from Alt+F4 on the desktop"
    [Windows98Probe]::ClickScreen(820, 640, 1)
    [System.Windows.Forms.SendKeys]::SendWait('%{F4}')
    Start-Sleep 4
    State 'shutdown'
    [System.Windows.Forms.SendKeys]::SendWait('{ESC}')
    Start-Sleep 1
    "===== the Start menu, its Settings, and the taskbar's right-click menu"
    [System.Windows.Forms.SendKeys]::SendWait('^{ESC}')
    Start-Sleep 3
    State 'startmenu'
    [System.Windows.Forms.SendKeys]::SendWait('s')
    Start-Sleep 3
    State 'startmenu-settings'
    [System.Windows.Forms.SendKeys]::SendWait('{ESC}')
    [System.Windows.Forms.SendKeys]::SendWait('{ESC}')
    Start-Sleep 1
    foreach ($submenu in @(@('f', 'find'), @('p', 'programs'), @('d', 'documents'), @('a', 'favorites'))) {
        [System.Windows.Forms.SendKeys]::SendWait('^{ESC}')
        Start-Sleep 2
        [System.Windows.Forms.SendKeys]::SendWait($submenu[0])
        Start-Sleep 3
        State "startmenu-$($submenu[1])"
        [System.Windows.Forms.SendKeys]::SendWait('{ESC}')
        [System.Windows.Forms.SendKeys]::SendWait('{ESC}')
        Start-Sleep 1
    }
    "===== Quick Launch added once"
    Get-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Explorer' -ErrorAction SilentlyContinue |
        ForEach-Object { "  Win98QuickLaunch2 = $($_.Win98QuickLaunch2)" }
    "===== Start, Find, On the Internet"
    [System.Windows.Forms.SendKeys]::SendWait('^{ESC}')
    Start-Sleep 2
    [System.Windows.Forms.SendKeys]::SendWait('f')
    Start-Sleep 2
    [System.Windows.Forms.SendKeys]::SendWait('i')
    Start-Sleep 8
    State 'find-internet'
    Get-Process iexplore, msedge -ErrorAction SilentlyContinue | Group-Object Name |
        ForEach-Object { "  $($_.Name) processes: $($_.Count)" }
    Get-Process iexplore, msedge -ErrorAction SilentlyContinue | Stop-Process -Force
    "===== Start, Find, People"
    [System.Windows.Forms.SendKeys]::SendWait('^{ESC}')
    Start-Sleep 2
    [System.Windows.Forms.SendKeys]::SendWait('f')
    Start-Sleep 2
    [System.Windows.Forms.SendKeys]::SendWait('p')
    Start-Sleep 8
    State 'find-people'
    [System.Windows.Forms.SendKeys]::SendWait('{ESC}')
    Start-Sleep 2
    "--- the taskbar's windows"
    [Windows98Probe]::Tree('Shell_TrayWnd')
    [Windows98Probe]::ClickScreen(700, 750, 2)
    Start-Sleep 3
    State 'taskbar-menu'
    [System.Windows.Forms.SendKeys]::SendWait('{ESC}')
    Start-Sleep 1
    "===== Display Properties"
    $dll = "$env:windir\System32\ExplorerFrame.dll"
    $desktopKey = 'HKCU:\Control Panel\Desktop'
    "  schemes: $((Get-Item 'HKCU:\Control Panel\Appearance\Schemes' -ErrorAction SilentlyContinue).Property -join '; ')"
    foreach ($page in 0, 1, 2, 3, 4, 5) {
        $sheet = Start-Process "$env:windir\System32\rundll32.exe" -ArgumentList "`"$dll`",Win98DisplayProperties $page" -PassThru
        Start-Sleep 6
        State "display-$page"
        if ($page -eq 2) {
            [Windows98Probe]::Choose('Display Properties', 1000, 1)
            Start-Sleep 5
            State 'display-saver-chosen'
            [Windows98Probe]::Apply('Display Properties')
            Start-Sleep 3
            "  screen saver now: $((Get-ItemProperty $desktopKey).'SCRNSAVE.EXE')"
        }
        if ($page -eq 3) {
            [Windows98Probe]::Choose('Display Properties', 1400, 0)
            Start-Sleep 2
            [Windows98Probe]::Choose('Display Properties', 1403, 3)
            Start-Sleep 2
            State 'display-scheme-chosen'
            [Windows98Probe]::Apply('Display Properties')
            Start-Sleep 5
            State 'display-scheme-applied'
            "  scheme now: $((Get-ItemProperty 'HKCU:\Control Panel\Appearance').Current)"
            "  desktop colour now: $((Get-ItemProperty 'HKCU:\Control Panel\Colors').Background)"
        }
        if ($page -eq 4) {
            [Windows98Probe]::Tick('Display Properties', 1010)
            Start-Sleep 1
            [Windows98Probe]::Apply('Display Properties')
            Start-Sleep 4
            "  icon size now: $((Get-ItemProperty "$desktopKey\WindowMetrics").'Shell Icon Size')"
        }
        "  sheet still running: $(-not $sheet.HasExited)"
        if (-not $sheet.HasExited) { $sheet.Kill() }
        Start-Sleep 1
    }
    if (Get-Process | Where-Object { $_.ProcessName -like '*.scr' }) { "  a screen saver is still running" }
    "===== uninstalling puts Windows' list back"
    $remove = Get-ChildItem "$installed\unins*.exe", "$installed\Uninstall*.exe" -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($remove) {
        $removing = Start-Process $remove.FullName -ArgumentList '/S', "_?=$installed" -PassThru
        if (-not $removing.WaitForExit(180000)) { "  uninstaller still running"; $removing.Kill() }
        Settings 'after uninstalling'
    } else { "  no uninstaller found" }
    FinalReport
    return
}
Idle 10 'after installing'
State 'settled'
DesktopWindows "ExplorerEx's, settled"

"===== preparing the hooks again, to see what the loader says"
& "$installed\ExplorerEx.Loader.exe" prepare "$installed" 2>&1 | ForEach-Object { "  $_" }
"  exit $LASTEXITCODE"
Get-ChildItem "$installed\*.bin" | ForEach-Object { "  $($_.Name)" }
"===== another program opens C:\Windows"
Start-Process cmd.exe -ArgumentList '/c start "" "C:\Windows"'
Start-Sleep 10
State 'folder'
[Windows98Probe]::Watch('CabinetWClass', 5000)
Idle 10 'with a folder open'
[Windows98Probe]::Watch('Progman', 4000)
"===== narrowed and widened again, the toolbar keeps its rows"
[Windows98Probe]::Drag('CabinetWClass')
Start-Sleep 2
State 'dragged'
"===== a wide window keeps its three toolbar rows"
[Windows98Probe]::Maximize('CabinetWClass')
Start-Sleep 5
State 'maximized'
"===== Properties with nothing selected"
[Windows98Probe]::Command('CabinetWClass', 0x7013)
Start-Sleep 5
State 'properties'
"===== the menu bar's first name clicked, with the mouse"
"  $([Windows98Probe]::ClickMenuBar('CabinetWClass'))"
Shot 'menubar-click'
[System.Windows.Forms.SendKeys]::SendWait('{ESC}')
Start-Sleep 1
[System.Windows.Forms.SendKeys]::SendWait('{ESC}')
Start-Sleep 1
"===== the File menu opened with Alt+F"
[Windows98Probe]::Focus('CabinetWClass', $null) | Out-Null
[System.Windows.Forms.SendKeys]::SendWait('%f')
Start-Sleep 2
"  $([Windows98Probe]::OpenMenu())"
Shot 'menubar-altf'
[System.Windows.Forms.SendKeys]::SendWait('{ESC}')
Start-Sleep 1
[System.Windows.Forms.SendKeys]::SendWait('{ESC}')
Start-Sleep 1
"===== Folder Options from the folder window's menu"
[Windows98Probe]::Command('CabinetWClass', 0xA123)
Start-Sleep 6
State 'folderoptions'
"===== My Computer"
Start-Process cmd.exe -ArgumentList '/c start "" "::{20D04FE0-3AEA-1069-A2D8-08002B30309D}"'
Start-Sleep 10
State 'mycomputer'
Threads 'with-folders'
Start-Sleep 2
Threads 'with-folders-again'
[Windows98Probe]::Watch('CabinetWClass', 4000)

"===== show in folder"
Get-Process explorer | ForEach-Object { "  before: explorer $($_.Id)" }
[Windows98Probe]::ShowInFolder('C:\Users\Public\Desktop')
Start-Sleep 6
State 'showinfolder'
"===== explorer.exe /select"
Start-Process explorer.exe -ArgumentList '/select,C:\Windows\System32\notepad.exe'
Start-Sleep 10
State 'select'

"===== Control Panel, category view"
Start-Process explorer.exe -ArgumentList 'shell:::{26EE0668-A00A-44D7-9371-BEB064C98683}'
Start-Sleep 10
State 'controlpanel'

"===== a zip opened, as a double-click opens it"
$zipFrom = Join-Path $env:TEMP 'ziptry'
New-Item -ItemType Directory -Force -Path $zipFrom | Out-Null
Set-Content -Path (Join-Path $zipFrom 'readme.txt') -Value 'inside the zip'
$zip = Join-Path $env:TEMP 'try.zip'
Compress-Archive -Path "$zipFrom\*" -DestinationPath $zip -Force
Start-Process $zip
Start-Sleep 8
State 'zip'
"  explorer.exe processes: $((Get-Process explorer -ErrorAction SilentlyContinue | ForEach-Object { $_.Id }) -join ', ')"
"===== the folder-window host classes, as Windows registers them"
foreach ($c in '{682159d9-c321-47ca-b3f1-30e36b2ec8b9}', '{ceff45ee-c862-41de-aee2-a022c81eda92}',
               '{5bd95610-9434-43c2-886c-57852cc8a120}', '{75dff2b7-6936-4c06-a8bb-676a7b00b24b}') {
    $k = Get-Item "Registry::HKEY_CLASSES_ROOT\CLSID\$c" -ErrorAction SilentlyContinue
    $local = (Get-ItemProperty "Registry::HKEY_CLASSES_ROOT\CLSID\$c\LocalServer32" -ErrorAction SilentlyContinue).'(default)'
    $inproc = (Get-ItemProperty "Registry::HKEY_CLASSES_ROOT\CLSID\$c\InprocServer32" -ErrorAction SilentlyContinue).'(default)'
    "  $c $(if ($k) { $k.GetValue('') }) | local: $local | inproc: $inproc"
}
"===== the windows Windows' shell knows of (ShellWindows)"
try {
    foreach ($w in (New-Object -ComObject Shell.Application).Windows()) {
        "  $($w.HWND): $($w.LocationName) | $($w.LocationURL)"
    }
} catch { "  $($_.Exception.Message)" }

"===== wallpaper, as Settings sets it (IDesktopWallpaper)"
$wpDumps = 'HKLM:\SOFTWARE\Microsoft\Windows\Windows Error Reporting\LocalDumps\SystemSettings.exe'
New-Item -Path $wpDumps -Force | Out-Null
Set-ItemProperty -Path $wpDumps -Name DumpFolder -Value "$log\dumps" -Type ExpandString
Set-ItemProperty -Path $wpDumps -Name DumpType -Value 1 -Type DWord
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
[ComImport, Guid("B92B56A9-8B55-4E14-9A89-0199BBB6F93B"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
public interface IDesktopWallpaper {
    void SetWallpaper([MarshalAs(UnmanagedType.LPWStr)] string monitorID, [MarshalAs(UnmanagedType.LPWStr)] string wallpaper);
}
public static class Wallpaper {
    public static string Set(string path) {
        try {
            var t = Type.GetTypeFromCLSID(new Guid("C2CF3110-460E-4fc1-B9D0-8A1C0C9CC4BD"));
            var w = (IDesktopWallpaper)Activator.CreateInstance(t);
            w.SetWallpaper(null, path);
            return "set";
        } catch (Exception e) { return e.GetType().Name + " 0x" + e.HResult.ToString("X8") + ": " + e.Message; }
    }
}
'@
$img = Get-ChildItem "$env:WINDIR\Web\Wallpaper" -Recurse -Include *.jpg | Select-Object -First 1
"IDesktopWallpaper.SetWallpaper($($img.FullName)): $([Wallpaper]::Set($img.FullName))"
Start-Sleep 5
State 'wallpaper'
DesktopWindows "ExplorerEx's, after the wallpaper changed"

$diagnose = "$installed\FolderWindows\diagnose.ps1"
if (Test-Path $diagnose) {
    Stop-Process -Id $listener.Id -Force
    "===== the installed diagnostic script"
    powershell -NoProfile -ExecutionPolicy Bypass -File $diagnose -Seconds 10 -Report "$log\report.txt"
    $listener = Start-Process "$Work\debuglog.exe" -PassThru -NoNewWindow -RedirectStandardOutput "$log\debug2.txt"
}
"===== desktop"
"  start mark left: $((Get-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced' -ErrorAction SilentlyContinue).Win98DesktopStarting)"
(New-Object -ComObject Shell.Application).MinimizeAll()
Start-Sleep 5
State 'desktop'
FinalReport
