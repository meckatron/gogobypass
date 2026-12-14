# modscan.ps1 — who carries LockDownBrowser.dll (answers LDB-Q-01 / LDB-Q-08)
# Read-only. Run elevated for full module visibility.
[CmdletBinding()] param([string]$OutDir = '')
$ErrorActionPreference = 'Continue'
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
if (-not $OutDir) { $OutDir = Join-Path (Split-Path -Parent $PSCommandPath) '..\traces' }
$out = Join-Path $OutDir "modscan-$stamp.txt"
"# modscan $stamp elevation=$([Security.Principal.WindowsPrincipal]::new([Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole('Administrators'))" | Tee-Object -FilePath $out

$self = $PID
"self pid=$self" | Tee-Object -FilePath $out -Append

# 1) every process, its image, and whether the LDB hook DLL is inside it
$rows = foreach ($p in Get-Process) {
    $mods = $null
    try { $mods = $p.Modules | Where-Object { $_.ModuleName -match 'LockDownBrowser' } } catch { }
    [pscustomobject]@{
        Pid      = $p.Id
        Name     = $p.ProcessName
        Path     = $(try { $p.Path } catch { $null })
        HasHook  = [bool]$mods
        HookPath = $(if ($mods) { ($mods | ForEach-Object { $_.FileName }) -join ';' } else { $null })
    }
}
$injected = $rows | Where-Object HasHook
"hook-dll-loaded-count=$($injected.Count)" | Tee-Object -FilePath $out -Append
$rows | Sort-Object HasHook, Name | Format-Table -AutoSize | Out-String -Width 250 | Add-Content $out
$rows | Where-Object HasHook | Format-Table Pid, Name, Path, HookPath -AutoSize | Out-String -Width 250 | Tee-Object -FilePath $out -Append

# 2) is our own process injected? (matters for the design: if yes, LDB hooks us directly)
"self-injected=$([bool]($rows | Where-Object { $_.Pid -eq $self -and $_.HasHook }))" | Tee-Object -FilePath $out -Append

# 3) top-level windows with class + owning image (identifies LDB window classes in use)
Add-Type -Name W -Namespace Probe -MemberDefinition @'
[DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr p);
[DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, System.Text.StringBuilder s, int n);
[DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowTextW(IntPtr h, System.Text.StringBuilder s, int n);
[DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
[DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
[DllImport("user32.dll")] public static extern int GetWindowLong(IntPtr h, int i);
[DllImport("user32.dll")] public static extern IntPtr GetWindow(IntPtr h, uint c);
public delegate bool EnumProc(IntPtr h, IntPtr p);
'@
$wins = [System.Collections.Generic.List[object]]::new()
$cb = [Probe.W+EnumProc]{
    param($h, $p)
    $pid2 = 0; [void][Probe.W]::GetWindowThreadProcessId($h, [ref]$pid2)
    $sb = [System.Text.StringBuilder]::new(256); [void][Probe.W]::GetClassName($h, $sb, 256)
    $tb = [System.Text.StringBuilder]::new(256); [void][Probe.W]::GetWindowTextW($h, $tb, 256)
    $ex = [Probe.W]::GetWindowLong($h, -20)
    $wins.Add([pscustomobject]@{ Hwnd = ('0x{0:x}' -f $h.ToInt64()); Pid = $pid2; Vis = [Probe.W]::IsWindowVisible($h); Topmost = [bool]($ex -band 0x8); Class = $sb.ToString(); Caption = $tb.ToString() })
    $true
}
[void][Probe.W]::EnumWindows($cb, [IntPtr]::Zero)
"`n# top-level windows (topmost flag included)" | Add-Content $out
$wins | Where-Object { $_.Caption -or $_.Class -match 'LockDown|Cef|Chrome' } | Sort-Object Pid | Format-Table -AutoSize | Out-String -Width 250 | Add-Content $out
"written: $out"
Get-Content $out
