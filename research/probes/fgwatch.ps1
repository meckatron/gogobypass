# fgwatch.ps1 — logs every foreground change, and every LockDown class window's state transition.
# Answers LDB-Q-04 / LDB-Q-06. Read-only. Stop with Ctrl+C or DurationSec.
[CmdletBinding()] param([int]$DurationSec = 180, [string]$OutDir = '')
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
if (-not $OutDir) { $OutDir = Join-Path (Split-Path -Parent $PSCommandPath) '..\traces' }
$out = Join-Path $OutDir "fgwatch-$stamp.txt"
$log = { param($t, $msg) ('{0} {1}' -f $t, $msg) | Tee-Object -FilePath $out -Append }

Add-Type -Name F -Namespace Probe -MemberDefinition @'
[DllImport("user32.dll")] public static extern IntPtr SetWinEventHook(uint a, uint b, IntPtr m, WinEventProc cb, uint p, uint t, uint f);
[DllImport("user32.dll")] public static extern bool UnhookWinEvent(IntPtr h);
[DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
[DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, System.Text.StringBuilder s, int n);
[DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowTextW(IntPtr h, System.Text.StringBuilder s, int n);
[DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
[DllImport("user32.dll")] public static extern int GetWindowLong(IntPtr h, int i);
[DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
[DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr p);
[DllImport("user32.dll")] public static extern IntPtr FindWindow(string c, string n);
[DllImport("kernel32.dll", CharSet=CharSet.Unicode)] public static extern bool QueryFullProcessImageName(IntPtr h, uint f, System.Text.StringBuilder s, ref uint n);
[DllImport("kernel32.dll")] public static extern IntPtr OpenProcess(uint a, bool i, uint pid);
[DllImport("kernel32.dll")] public static extern bool CloseHandle(IntPtr h);
[DllImport("user32.dll")] public static extern IntPtr OpenInputDesktop(uint f, bool i, uint a);
[DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern bool GetUserObjectInformation(IntPtr h, int i, System.Text.StringBuilder s, int n, out int need);
[DllImport("user32.dll")] public static extern bool CloseDesktop(IntPtr h);
public delegate void WinEventProc(IntPtr hook, uint ev, IntPtr hwnd, int obj, int child, uint thread, uint ms);
public delegate bool EnumProc(IntPtr h, IntPtr p);
'@

function Desc([IntPtr]$h) {
    if ($h -eq [IntPtr]::Zero) { return 'hwnd=0x0 (none)' }
    $pid2 = 0; [void][Probe.F]::GetWindowThreadProcessId($h, [ref]$pid2)
    $c = [System.Text.StringBuilder]::new(256); [void][Probe.F]::GetClassName($h, $c, 256)
    $t = [System.Text.StringBuilder]::new(256); [void][Probe.F]::GetWindowTextW($h, $t, 256)
    $ex = [Probe.F]::GetWindowLong($h, -20)
    $img = '?'
    $hp = [Probe.F]::OpenProcess(0x1000, $false, $pid2)
    if ($hp -ne [IntPtr]::Zero) {
        $sb = [System.Text.StringBuilder]::new(520); $n = 520
        if ([Probe.F]::QueryFullProcessImageName($hp, 0, $sb, [ref]$n)) { $img = $sb.ToString() }
        [void][Probe.F]::CloseHandle($hp)
    }
    'hwnd=0x{0:x} pid={1} img={2} vis={3} topmost={4} class=[{5}] caption=[{6}]' -f $h.ToInt64(), $pid2, $img, [Probe.F]::IsWindowVisible($h), [bool]($ex -band 0x8), $c, $t
}
function InputDesk {
    $d = [Probe.F]::OpenInputDesktop(0, $false, 0x0001)
    if ($d -eq [IntPtr]::Zero) { return '?' }
    $sb = [System.Text.StringBuilder]::new(256); $n = 0
    [void][Probe.F]::GetUserObjectInformation($d, 2, $sb, 512, [ref]$n)
    [void][Probe.F]::CloseDesktop($d)
    $sb.ToString()
}

& $log (Get-Date -Format o) "start desk=$(InputDesk) pid=$PID"

# foreground hook
$cb = [Probe.F+WinEventProc]{
    param($hook, $ev, $hwnd, $obj, $child, $thread, $ms)
    $name = switch ($ev) { 3 { 'FOREGROUND' } 0x11 { 'MINIMIZESTART' } 0x12 { 'MINIMIZEEND' } 0x8004 { 'CAPTURESTART' } 0x8005 { 'CAPTUREEND' } default { "ev0x{0:x}" -f $ev } }
    & $log (Get-Date -Format o) "$name $((Desc $hwnd)) desk=$(InputDesk)"
}
$hHook = [Probe.F]::SetWinEventHook(3, 0x8005, [IntPtr]::Zero, $cb, 0, 0, 2)  # OUTOFCONTEXT, all procs

# poller: foreground stability + LockDown window state transitions
$known = @{}
$prevFg = [IntPtr]::Zero
$prevAt = Get-Date
$end = (Get-Date).AddSeconds($DurationSec)
Add-Type -AssemblyName System.Windows.Forms
while ((Get-Date) -lt $end) {
    [System.Windows.Forms.Application]::DoEvents()
    Start-Sleep -Milliseconds 100
    $fg = [Probe.F]::GetForegroundWindow()
    if ($fg -ne $prevFg) {
        $held = [int]((Get-Date) - $prevAt).TotalMilliseconds
        & $log (Get-Date -Format o) "poll-fg-change after ${held}ms -> $((Desc $fg))"
        $prevFg = $fg; $prevAt = Get-Date
    }
    $cbw = [Probe.F+EnumProc]{
        param($h, $p)
        $c = [System.Text.StringBuilder]::new(256); [void][Probe.F]::GetClassName($h, $c, 256)
        if ($c -match 'LockDown|CLDB') {
            $key = $h.ToInt64()
            $state = '{0}|{1}|{2}' -f [Probe.F]::IsWindowVisible($h), [bool]([Probe.F]::GetWindowLong($h, -20) -band 0x8), [IntPtr]::Zero.Equals($prevFg)
            if (-not $known.ContainsKey($key) -or $known[$key] -ne $state) {
                $known[$key] = $state
                & $log (Get-Date -Format o) "ldb-window-state $((Desc $h))"
            }
        }
        $true
    }
    [void][Probe.F]::EnumWindows($cbw, [IntPtr]::Zero)
}
[void][Probe.F]::UnhookWinEvent($hHook)
& $log (Get-Date -Format o) 'stop'
Get-Content $out
