# Describes the desktop as windows: every Progman and WorkerW window and all
# that is inside them, and for each icon list (SysListView32) its colours,
# styles, view and where its first items are. Run on Windows' own desktop and
# on ExplorerEx's, the two can be compared line by line.

Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Text;
using System.Collections.Generic;

public static class DesktopProbe {
    delegate bool Each(IntPtr w, IntPtr data);
    [DllImport("user32.dll")] static extern bool EnumWindows(Each each, IntPtr data);
    [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr parent, Each each, IntPtr data);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetClassName(IntPtr w, StringBuilder s, int n);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetWindowText(IntPtr w, StringBuilder s, int n);
    [DllImport("user32.dll")] static extern IntPtr GetParent(IntPtr w);
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr w);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr w, out uint process);
    [DllImport("user32.dll", EntryPoint = "GetWindowLongPtrW")] static extern IntPtr GetLong(IntPtr w, int index);
    [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr w, out Rect r);
    [DllImport("user32.dll")] public static extern IntPtr GetShellWindow();
    [DllImport("user32.dll", EntryPoint = "SendMessageW")] static extern IntPtr Send(IntPtr w, int m, IntPtr wp, IntPtr lp);
    [DllImport("kernel32.dll")] static extern IntPtr OpenProcess(uint access, bool inherit, uint id);
    [DllImport("kernel32.dll")] static extern IntPtr VirtualAllocEx(IntPtr p, IntPtr at, IntPtr size, uint type, uint protect);
    [DllImport("kernel32.dll")] static extern bool VirtualFreeEx(IntPtr p, IntPtr at, IntPtr size, uint type);
    [DllImport("kernel32.dll")] static extern bool ReadProcessMemory(IntPtr p, IntPtr from, byte[] to, IntPtr size, out IntPtr read);
    [DllImport("kernel32.dll")] static extern bool WriteProcessMemory(IntPtr p, IntPtr to, byte[] from, IntPtr size, out IntPtr written);
    [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);
    [StructLayout(LayoutKind.Sequential)] struct Rect { public int L, T, R, B; }

    static string Class(IntPtr w) { var s = new StringBuilder(256); GetClassName(w, s, 256); return s.ToString(); }
    static string Text(IntPtr w) { var s = new StringBuilder(256); GetWindowText(w, s, 256); return s.ToString(); }

    static string Line(IntPtr w, int depth) {
        Rect r; GetWindowRect(w, out r);
        uint pid; GetWindowThreadProcessId(w, out pid);
        return new string(' ', 2 + depth * 2) + String.Format("{0:X} {1} \"{2}\" pid {3} {4} style {5:X8} ex {6:X8} rect {7},{8}-{9},{10}",
            w.ToInt64(), Class(w), Text(w), pid, IsWindowVisible(w) ? "visible" : "hidden",
            GetLong(w, -16).ToInt64() & 0xFFFFFFFF, GetLong(w, -20).ToInt64() & 0xFFFFFFFF, r.L, r.T, r.R, r.B);
    }

    static int Depth(IntPtr w, IntPtr top) { int d = 0; for (IntPtr p = GetParent(w); p != IntPtr.Zero && p != top; p = GetParent(p)) d++; return d + 1; }

    public static string Describe() {
        var o = new StringBuilder();
        o.AppendLine(String.Format("  shell window {0:X}", GetShellWindow().ToInt64()));
        var tops = new List<IntPtr>();
        EnumWindows((w, d) => { string c = Class(w); if (c == "Progman" || c == "WorkerW") tops.Add(w); return true; }, IntPtr.Zero);
        foreach (var top in tops) {
            o.AppendLine(Line(top, 0));
            var kids = new List<IntPtr>();
            EnumChildWindows(top, (w, d) => { kids.Add(w); return true; }, IntPtr.Zero);
            foreach (var k in kids) {
                o.AppendLine(Line(k, Depth(k, top)));
                if (Class(k) == "SysListView32") o.Append(ListView(k, 2 + Depth(k, top) * 2 + 2));
            }
        }
        return o.ToString();
    }

    static string ListView(IntPtr lv, int indent) {
        string pad = new string(' ', indent);
        var o = new StringBuilder();
        int count = Send(lv, 0x1004, IntPtr.Zero, IntPtr.Zero).ToInt32();                  // LVM_GETITEMCOUNT
        o.AppendLine(pad + String.Format("bk {0:X8} textbk {1:X8} text {2:X8} lvex {3:X8} view {4} items {5}",
            Send(lv, 0x1000, IntPtr.Zero, IntPtr.Zero).ToInt64() & 0xFFFFFFFF,             // LVM_GETBKCOLOR
            Send(lv, 0x1025, IntPtr.Zero, IntPtr.Zero).ToInt64() & 0xFFFFFFFF,             // LVM_GETTEXTBKCOLOR
            Send(lv, 0x1023, IntPtr.Zero, IntPtr.Zero).ToInt64() & 0xFFFFFFFF,             // LVM_GETTEXTCOLOR
            Send(lv, 0x1037, IntPtr.Zero, IntPtr.Zero).ToInt64() & 0xFFFFFFFF,             // LVM_GETEXTENDEDLISTVIEWSTYLE
            Send(lv, 0x108F, IntPtr.Zero, IntPtr.Zero).ToInt32(), count));                 // LVM_GETVIEW
        uint pid; GetWindowThreadProcessId(lv, out pid);
        IntPtr proc = OpenProcess(0x0008 | 0x0010 | 0x0020, false, pid);
        if (proc == IntPtr.Zero) { o.AppendLine(pad + "cannot open its process"); return o.ToString(); }
        IntPtr mem = VirtualAllocEx(proc, IntPtr.Zero, (IntPtr)4096, 0x3000, 0x04);
        IntPtr n;
        for (int i = 0; i < Math.Min(count, 25); i++) {
            Send(lv, 0x1010, (IntPtr)i, mem);                                                // LVM_GETITEMPOSITION
            var pt = new byte[8]; ReadProcessMemory(proc, mem, pt, (IntPtr)8, out n);
            // LVITEMW (64-bit): mask 0, iItem 4, iSubItem 8, state 12, stateMask 16, pszText 24, cchTextMax 32
            var item = new byte[88];
            BitConverter.GetBytes(0x1).CopyTo(item, 0);
            BitConverter.GetBytes(i).CopyTo(item, 4);
            BitConverter.GetBytes(mem.ToInt64() + 512).CopyTo(item, 24);
            BitConverter.GetBytes(260).CopyTo(item, 32);
            WriteProcessMemory(proc, mem + 256, item, (IntPtr)item.Length, out n);
            Send(lv, 0x1073, (IntPtr)i, mem + 256);                                          // LVM_GETITEMTEXTW
            var text = new byte[520]; ReadProcessMemory(proc, mem + 512, text, (IntPtr)520, out n);
            string name = Encoding.Unicode.GetString(text); int z = name.IndexOf('\0'); if (z >= 0) name = name.Substring(0, z);
            o.AppendLine(pad + String.Format("item {0} at {1},{2} \"{3}\"", i, BitConverter.ToInt32(pt, 0), BitConverter.ToInt32(pt, 4), name));
        }
        VirtualFreeEx(proc, mem, IntPtr.Zero, 0x8000);
        CloseHandle(proc);
        return o.ToString();
    }
}
'@

function DesktopWindows($when) {
    "===== the desktop as windows, $when"
    [DesktopProbe]::Describe()
}
