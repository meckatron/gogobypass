# selftest.ps1 — repeatable check of the hotkey/restore path without a browser window.
# Run elevated (injected input is dropped while an elevated window is foreground).
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSCommandPath | Split-Path -Parent
$exe = Join-Path $root 'win\build\ldb-bypass.exe'
$state = Join-Path $env:LOCALAPPDATA 'ldb-bypass\state.txt'
$fails = 0
$traceDir = Join-Path $root 'research\traces'
New-Item -ItemType Directory -Force -Path $traceDir | Out-Null
Start-Transcript -Path (Join-Path $traceDir 'selftest.log') -Force | Out-Null

Add-Type -Name T -Namespace Self -MemberDefinition @'
[DllImport("user32.dll")] public static extern System.IntPtr GetForegroundWindow();
[DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(System.IntPtr h, System.Text.StringBuilder s, int n);
[DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern System.IntPtr FindWindow(string c, string n);
[DllImport("user32.dll")] public static extern bool IsWindowVisible(System.IntPtr h);
[DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(System.IntPtr h, out uint pid);
'@

function Check($name, [bool]$ok) {
    if ($ok) { "PASS $name" } else { "FAIL $name"; $script:fails++ }
}
function FgImage {
    $h = [Self.T]::GetForegroundWindow(); $pid2 = 0
    [void][Self.T]::GetWindowThreadProcessId($h, [ref]$pid2)
    (Get-Process -Id $pid2 -ErrorAction SilentlyContinue).Path
}
function BarVisible { [Self.T]::IsWindowVisible([Self.T]::FindWindow('Shell_TrayWnd', $null)) }
function StateLines { if (Test-Path $state) { (Get-Content $state | Where-Object { $_ }).Count } else { 0 } }
function Chord($what) { Start-Process powershell -Verb RunAs -WindowStyle Hidden -Wait -ArgumentList '-NoProfile','-ExecutionPolicy','Bypass','-File',(Join-Path $root 'tools\chord.ps1'),$what }

$elevated = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole('Administrators')
if (-not $elevated) { Write-Host 'run this elevated'; exit 2 }

$note = Start-Process notepad -PassThru
Start-Sleep 2
$env:LDBBYPASS_INJECTED = '1'
$tool = Start-Process $exe -PassThru
Start-Sleep 4
$log = Get-ChildItem (Join-Path $env:LOCALAPPDATA 'ldb-bypass\run-*.log') -ErrorAction SilentlyContinue |
       Sort-Object LastWriteTime -Descending | Select-Object -First 1
Check 'hook installed' ([bool](Select-String -Path $log.FullName -Pattern 'hook: installed' -Quiet))
Check 'tool alive' (-not $tool.HasExited)

Chord 'leave'; Start-Sleep 2
Check 'left the browser context' ((FgImage) -notmatch 'ldb-bypass')

Chord 'return'; Start-Sleep 2
Check 'taskbar hidden after return' (-not (BarVisible))
Check 'state file holds taskbar' ((StateLines) -gt 0)

Chord 'leave'; Start-Sleep 2
Check 'taskbar shown again on leave' (BarVisible)

Start-Process $exe -ArgumentList '--stop' -Wait | Out-Null
Start-Sleep 3
Check 'tool stopped' ([bool]((Get-Process -Id $tool.Id -ErrorAction SilentlyContinue) -eq $null))
Check 'taskbar restored' (BarVisible)
Check 'state file drained' ((StateLines) -eq 0)

if (-not $note.HasExited) { Stop-Process -Id $note.Id -Force }
"---"
"fails=$fails"
Stop-Transcript | Out-Null
exit $fails
