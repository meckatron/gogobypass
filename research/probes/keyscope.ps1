# keyscope.ps1 — LL keyboard hook that logs every key and can swallow Alt+Tab / Win keys.
# Answers LDB-Q-01, LDB-Q-02, LDB-Q-03.
#   -Mode log  : observe only (proves whether LDB's hook still acts after ours)
#   -Mode eat  : swallow Alt+Tab, Ctrl+Esc, Win keys (proves chain position when it changes behaviour)
# F8 toggles eat at runtime, F9 quits. Start with -Mode log.
[CmdletBinding()] param([ValidateSet('log','eat')][string]$Mode = 'log', [int]$DurationSec = 300, [string]$OutDir = '')
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
if (-not $OutDir) { $OutDir = Join-Path (Split-Path -Parent $PSCommandPath) '..\traces' }
$out = Join-Path $OutDir "keyscope-$Mode-$stamp.txt"

Add-Type -TypeDefinition @'
using System; using System.IO; using System.Runtime.InteropServices; using System.Threading;
public static class KeyScope {
  [StructLayout(LayoutKind.Sequential)] public struct KBDLL { public uint vkCode, scanCode, flags, time; public UIntPtr extra; }
  [StructLayout(LayoutKind.Sequential)] public struct MSG { public IntPtr h; public uint m; public UIntPtr w, l; public uint t, x, y; }
  delegate IntPtr LLProc(int nCode, IntPtr wParam, IntPtr lParam);
  [DllImport("user32.dll")] static extern IntPtr SetWindowsHookEx(int id, LLProc cb, IntPtr mod, uint tid);
  [DllImport("user32.dll")] static extern bool UnhookWindowsHookEx(IntPtr h);
  [DllImport("user32.dll")] static extern IntPtr CallNextHookEx(IntPtr h, int code, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] static extern bool GetMessage(out MSG m, IntPtr h, uint a, uint b);
  [DllImport("user32.dll")] static extern bool TranslateMessage(ref MSG m);
  [DllImport("user32.dll")] static extern IntPtr DispatchMessage(ref MSG m);
  [DllImport("user32.dll")] static extern bool PostThreadMessage(uint t, uint m, UIntPtr w, IntPtr l);
  [DllImport("user32.dll")] static extern short GetAsyncKeyState(int vk);
  [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern IntPtr GetModuleHandle(string n);
  [DllImport("kernel32.dll")] static extern uint GetCurrentThreadId();
  static LLProc proc = Call; static IntPtr hook; static Thread th; static uint tid;
  public static volatile bool Eat; public static volatile bool Stop; public static string Log;
  public static void Write(string s) { try { File.AppendAllText(Log, s + "\r\n"); } catch { } }
  public static void Start(string log, bool eat) {
    Log = log; Eat = eat; th = new Thread(Run); th.IsBackground = true; th.SetApartmentState(ApartmentState.STA); th.Start();
  }
  static void Run() {
    tid = GetCurrentThreadId();
    hook = SetWindowsHookEx(13, proc, GetModuleHandle(null), 0);
    Write(hook == IntPtr.Zero ? "install FAILED err=" + Marshal.GetLastWin32Error() : "installed ok, eat=" + Eat);
    if (hook == IntPtr.Zero) return;
    MSG m;
    while (!Stop && GetMessage(out m, IntPtr.Zero, 0, 0)) { TranslateMessage(ref m); DispatchMessage(ref m); }
    UnhookWindowsHookEx(hook); Write("unhooked");
  }
  static IntPtr Call(int code, IntPtr w, IntPtr l) {
    if (code < 0) return CallNextHookEx(hook, code, w, l);
    int msg = (int)w; if (msg != 0x100 && msg != 0x104) return CallNextHookEx(hook, code, w, l);
    var k = (KBDLL)Marshal.PtrToStructure(l, typeof(KBDLL));
    bool inj = (k.flags & 0x10) != 0;
    Write(string.Format("{0:HH:mm:ss.fff} down vk=0x{1:x2} scan=0x{2:x2} flags=0x{3:x} inj={4} eat={5}", DateTime.Now, k.vkCode, k.scanCode, k.flags, inj, Eat));
    if (!inj) {
      if (k.vkCode == 0x77) { Eat = !Eat; Write("TOGGLE eat=" + Eat); }
      if (k.vkCode == 0x78) { Stop = true; PostThreadMessage(tid, 0x12, UIntPtr.Zero, IntPtr.Zero); }
      bool alt = (GetAsyncKeyState(0x12) & 0x8000) != 0, ctl = (GetAsyncKeyState(0x11) & 0x8000) != 0;
      if (Eat && ((k.vkCode == 0x09 && alt) || k.vkCode == 0x5B || k.vkCode == 0x5C || (k.vkCode == 0x1B && ctl))) {
        Write("   EATEN vk=0x" + k.vkCode.ToString("x2")); return (IntPtr)1;
      }
    }
    return CallNextHookEx(hook, code, w, l);
  }
}
'@
[KeyScope]::Start($out, ($Mode -eq 'eat'))
Write-Host "logging to $out  (F8 toggle eat, F9 quit, auto-stop ${DurationSec}s)"
$end = (Get-Date).AddSeconds($DurationSec)
while (-not [KeyScope]::Stop -and (Get-Date) -lt $end) { Start-Sleep -Milliseconds 200 }
[KeyScope]::Stop = $true
Start-Sleep -Milliseconds 500
Get-Content $out
