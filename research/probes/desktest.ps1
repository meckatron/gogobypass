# desktest.ps1 — measures the alternate-desktop technique (answers LDB-Q-05).
# What it proves:
#   1. a thread left on the LDB desktop keeps seeing LDB as foreground after SwitchDesktop
#      (i.e. LDB's own GetForegroundWindow() check cannot notice), and
#   2. whether input still reaches a window on the new desktop.
# Run elevated. It switches away for a few seconds and comes back. Read the report at the end.
[CmdletBinding()] param([string]$OutDir = '', [int]$AwaySec = 6)
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
if (-not $OutDir) { $OutDir = Join-Path (Split-Path -Parent $PSCommandPath) '..\traces' }
$out = Join-Path $OutDir "desktest-$stamp.txt"

Add-Type -TypeDefinition @'
using System; using System.IO; using System.Runtime.InteropServices; using System.Threading;
public static class DeskTest {
  [StructLayout(LayoutKind.Sequential, CharSet=CharSet.Unicode)] public struct WNDCLASS {
    public uint style; public IntPtr lpfnWndProc; public int cbClsExtra, cbWndExtra; public IntPtr hInstance, hIcon, hCursor, hbrBackground;
    public string lpszMenuName, lpszClassName; }
  [StructLayout(LayoutKind.Sequential)] public struct MSG { public IntPtr h; public uint m; public UIntPtr w, l; public uint t, x, y; }
  delegate IntPtr WndProc(IntPtr h, uint m, UIntPtr w, IntPtr l);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr OpenDesktop(string n, uint f, bool i, uint a);
  [DllImport("user32.dll")] public static extern IntPtr OpenInputDesktop(uint f, bool i, uint a);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr CreateDesktop(string n, string d, IntPtr dev, uint f, uint a, IntPtr sa);
  [DllImport("user32.dll")] public static extern bool SwitchDesktop(IntPtr h);
  [DllImport("user32.dll")] public static extern bool CloseDesktop(IntPtr h);
  [DllImport("user32.dll")] public static extern bool SetThreadDesktop(IntPtr h);
  [DllImport("user32.dll")] public static extern IntPtr GetThreadDesktop(uint t);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern bool GetUserObjectInformation(IntPtr h, int i, System.Text.StringBuilder s, int n, out int need);
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, System.Text.StringBuilder s, int n);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern ushort RegisterClass(ref WNDCLASS c);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr CreateWindowEx(uint ex, string cls, string name, uint st, int x, int y, int w, int h, IntPtr p, IntPtr m, IntPtr i, IntPtr lp);
  [DllImport("user32.dll")] public static extern IntPtr DefWindowProc(IntPtr h, uint m, UIntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern bool PeekMessage(out MSG m, IntPtr h, uint a, uint b, uint r);
  [DllImport("user32.dll")] public static extern bool TranslateMessage(ref MSG m);
  [DllImport("user32.dll")] public static extern IntPtr DispatchMessage(ref MSG m);
  [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int c);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool PostThreadMessage(uint t, uint m, UIntPtr w, IntPtr l);
  [DllImport("kernel32.dll")] public static extern uint GetCurrentThreadId();
  [DllImport("kernel32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr GetModuleHandle(string n);
  [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
  static int markerSeen; static IntPtr win; static ManualResetEvent live = new ManualResetEvent(false);
  static StreamWriter log; static IntPtr inputDesk, altDesk; static volatile bool stop; static uint altTid;
  public static string DeskName(IntPtr h) { var sb = new System.Text.StringBuilder(256); int n; GetUserObjectInformation(h, 2, sb, 512, out n); return sb.ToString(); }
  static void W(string s) { lock (log) { log.WriteLine(DateTime.Now.ToString("HH:mm:ss.fff") + " " + s); log.Flush(); } }
  static string Fg() { var h = GetForegroundWindow(); if (h == IntPtr.Zero) return "fg=NULL"; var sb = new System.Text.StringBuilder(128); GetClassName(h, sb, 256); return "fg=0x" + h.ToString("x") + " class=[" + sb + "]"; }
  public static void Run(string path, int awaySec) {
    log = new StreamWriter(path, false); stop = false;
    inputDesk = OpenInputDesktop(0, false, 0x01FF);
    W("input desktop = [" + DeskName(inputDesk) + "] handle=0x" + inputDesk.ToString("x"));
    altDesk = CreateDesktop("LDBTEST", null, IntPtr.Zero, 0, 0x01FF, IntPtr.Zero);
    if (altDesk == IntPtr.Zero) { W("CreateDesktop FAILED err=" + Marshal.GetLastWin32Error()); return; }
    W("alt desktop created handle=0x" + altDesk.ToString("x"));
    var prevFg = GetForegroundWindow(); W("foreground before switch = 0x" + prevFg.ToString("x"));
    var obs = new Thread(() => { while (!stop) { W("observer " + Fg()); Thread.Sleep(500); } });
    obs.IsBackground = true; obs.Start();
    Thread.Sleep(1200);
    var wk = new Thread(() => Worker()); wk.IsBackground = true; wk.Start();
    Thread.Sleep(700);
    W("SWITCH AWAY -> " + SwitchDesktop(altDesk));
    live.Set();
    Thread.Sleep(awaySec * 1000);
    var back = OpenDesktop("Default", 0, false, 0x01FF);
    if (back == IntPtr.Zero) { back = OpenInputDesktop(0, false, 0x01FF); W("Default open failed, using input desktop"); }
    bool okBack = false;
    for (int i = 0; i < 5 && !okBack; i++) { okBack = SwitchDesktop(back); if (!okBack) Thread.Sleep(200); }
    W("SWITCH BACK -> " + okBack);
    Thread.Sleep(400);
    // restore the pre-switch foreground, otherwise Default ends up with no focus owner
    for (int i = 0; i < 20 && GetForegroundWindow() == IntPtr.Zero; i++) {
      W("restoring foreground 0x" + prevFg.ToString("x") + " -> " + SetForegroundWindow(prevFg));
      Thread.Sleep(50);
    }
    Thread.Sleep(800);
    W("observer after return " + Fg());
    stop = true; PostThreadMessage(altTid, 0x12, UIntPtr.Zero, IntPtr.Zero);
    Thread.Sleep(300); log.Close();
  }
  static void Worker() {
    altTid = GetCurrentThreadId();
    if (!SetThreadDesktop(altDesk)) { W("worker SetThreadDesktop FAILED err=" + Marshal.GetLastWin32Error()); return; }
    W("worker bound to [" + DeskName(GetThreadDesktop(altTid)) + "]");
    var wc = new WNDCLASS(); wc.lpfnWndProc = Marshal.GetFunctionPointerForDelegate(new WndProc(Proc));
    wc.hInstance = GetModuleHandle(null); wc.lpszClassName = "DeskTestWnd";
    W("RegisterClass=" + RegisterClass(ref wc));
    var w = CreateWindowEx(0x8, "DeskTestWnd", "desktest", 0x10CF0000, 200, 200, 700, 400, IntPtr.Zero, IntPtr.Zero, wc.hInstance, IntPtr.Zero);
    W("CreateWindowEx=0x" + w.ToString("x") + " err=" + Marshal.GetLastWin32Error());
    if (w == IntPtr.Zero) return;
    win = w;
    W("waiting for desktop to become input...");
    if (!live.WaitOne(15000)) { W("never became input"); }
    ShowWindow(w, 5); W("after switch SetForegroundWindow=" + SetForegroundWindow(w) + " " + Fg());
    MSG m;
    for (int i = 0; i < 24 && !stop; i++) {
      while (PeekMessage(out m, IntPtr.Zero, 0, 0, 1)) { if (m.m == 0x12) break; TranslateMessage(ref m); DispatchMessage(ref m); }
      if (i == 2) { W("sending F15 marker"); keybd_event(0x7E, 0, 0, UIntPtr.Zero); keybd_event(0x7E, 0, 2, UIntPtr.Zero); }
      W("alt-desk fg " + Fg());
      Thread.Sleep(150);
    }
    W("marker received = " + (markerSeen != 0));
    while (!stop) { while (PeekMessage(out m, IntPtr.Zero, 0, 0, 1)) { TranslateMessage(ref m); DispatchMessage(ref m); } Thread.Sleep(50); }
    W("worker exit");
  }
  static IntPtr Proc(IntPtr h, uint msg, UIntPtr w, IntPtr l) {
    if (msg == 0x100 || msg == 0x104) { if (w.ToUInt64() == 0x7E) markerSeen = 1; W("ALT-DESK WINDOW GOT KEYDOWN vk=0x" + w.ToUInt64().ToString("x") + " -> input reaches the switched-to desktop"); }
    if (msg == 0x102) W("alt-desk window got char");
    return DefWindowProc(h, msg, w, l);
  }
}
'@
Write-Host "switching for $AwaySec s - type/hold keys on the new desktop when told, report below"
[DeskTest]::Run($out, $AwaySec)
Get-Content $out
