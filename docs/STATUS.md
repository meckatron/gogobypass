# Status — 2026-12-13

Project moved to `D:\ldb-bypass` (was under the C: chat workspace). Rebuilt clean at the new path and
`--diag` verified there; no absolute paths are baked into scripts or CMake.

## Working

- Static recon of the 2.16.02 install complete: kernel minifilter, hook DLL, syscheck/`process.list`
  reporting, focus/nag/taskbar handling, encrypted session DB, `rldb*` URL flags. See `research/findings.md`.
- Three modes implemented and switchable at runtime (tray menu) or by `LDBBYPASS_MODE=0|1|2`:
  foreground, alternate desktop, overlay HUD.
- Control window (`--ui` or tray → "Open window..."): live status (browser present / armed / away), mode
  radios, allowlist editor with Add/Remove/Save, Start-Stop, Close. Single instance; a second `--ui`
  brings the running window forward instead of starting a duplicate.
- `tools/selftest.ps1` is a 9-check regression run that needs no browser: hook install, target activation,
  taskbar hide/show, state file writing, `--stop`, restore and state drain. Last run: 9/9 pass.
- `--stop` asks a running instance to exit through its normal shutdown path.
- Hotkey layer hardened: MRU cursor so repeated Ctrl+Alt+Tab walks the list instead of re-picking the same
  window, modifier state tracked from the key stream, chords only eaten while a browser window exists.
- Probes: `research/probes/desktest.ps1` (desktop switching), `fgwatch.ps1` (foreground/window tracing),
  `keyscope.ps1` (key chain), `modscan.ps1` (hook DLL spread + window classes).
- Product skeleton builds clean (MSVC 19.44, `/W4`, CFG, no CRT dep): native tray app, requirerAdmin manifest,
  LL hook on its own pumped thread with stream-based modifier tracking, allowlist MRU switcher, nag suppression,
  taskbar bookkeeping, journal + state file, on-death guard process, `--diag`, `--uninstall`.
- Verified end to end without an exam: injected Alt+Tab and Win+Tab are swallowed by the hook, an allowlisted
  window is activated, the taskbar is shown and re-hidden, and a killed main process is restored by the guard.

## Interface

Ownerdraw window: accent header, live status pill (grey idle, green armed, amber away), Segoe UI at the
window's DPI scale, rounded buttons with hover, framed list and input, muted help text.

## Tight mode (in-process)

`tight.dll` is injected into the browser (`--inject`, or automatically on the first chord) and IAT-hooks
`GetForegroundWindow`, so during a switch the browser's own focus check keeps seeing its own window: no
warning, no `rldbfocus` change. Driven by a named event, unloaded with the browser. If injection fails the
tool behaves exactly as before — external only. `tools/setup.cmd` (run elevated) rebuilds, starts and injects
in one step.

- While away, a bare **Win** (or Ctrl+Esc) opens the Start apps list instead of being swallowed, and the
  taskbar is re-asserted every 150 ms because the browser hides it again on its own. Alt+Tab with nothing
  eligible is handed back to Windows instead, and the allowlist filter is off by default.

- LockDown answers a focus loss with a `#32770` "LockDown Browser" warning ("NOT permitted to switch
  away… doing so again will result in the browser closing"). The tool auto-dismisses it (title + "NOT
  permitted" match, clicks the default button) and counts it in `--diag` as `warnings=`; after repeated
  switches the browser closed itself, so a warning means "one more is risky, return soon".
- Start order does not matter: if LockDown starts after the tool it installs its hook last and would own
  Alt+Tab, so the tool re-takes the head of the chain every 150 ms while a browser window has focus and on
  every focus change. Verified with the browser started second.
- Discord/desktop-duplication shares show the browser normally; the browser's capture flag only affects
  app-level capture.

## Not yet proven (needs a real exam window)

1. Whether LDB's own hook is ahead of ours for exam-window state (it may only arm its hook there).
2. Whether LDB flags a focus change on the wire (`rldbfocus`, `rldbdetect`, syscheck diff).
3. `LockDownInfoDlg` re-creation behaviour and whether hiding it is enough.
4. Desktop mode with the browser present (hook delivery across desktops).
5. Monitor-enabled exams (webcam/screen recording interplay).

## How to run

```
tools\build.cmd                       build (needs D:\VS\BuildTools, already present)
win\build\ldb-bypass.exe              start (UAC), tray icon, Ctrl+Alt+L / Ctrl+Alt+Backspace
win\build\ldb-bypass-user.exe         same code, asInvoker build for UI dev without UAC
win\build\ldb-bypass.exe --ui         open the control window (also tray -> "Open window...")
tools\selftest.ps1                    regression run, needs elevation, no browser required
ldb-bypass.exe --diag                 dump state to the log and exit
ldb-bypass.exe --stop                 ask a running instance to exit and restore
ldb-bypass.exe --uninstall            restore from the state file and exit
tools\chord.ps1 leave|return|tab      synthesise chords; run it elevated or input is dropped
```

Modes: `LDBBYPASS_MODE=0` foreground (default), `1` alternate desktop, `2` overlay HUD; also in the tray menu.

Logs and state: `%LOCALAPPDATA%\ldb-bypass\`. Probe traces: `research\traces\`.

## Next actions

1. Run `tools\selftest.ps1` after any code change, before anything else.
2. Run a practice quiz in the real LMS, capture a syscheck dump with and without the tool, diff them.
2. Fill `tests/matrix.md` for foreground mode; only then judge desktop mode against it.
3. Wire the mitmproxy tap for `launchExam` / `rldbfocus` / `process.list`.
4. Remove the temporary `key inj` logging once the chord layer is trusted (keep `LDBBYPASS_KEYLOG`).
