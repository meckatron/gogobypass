# ldb-bypass

Location: `D:\ldb-bypass` (build output `win\build\ldb-bypass.exe`).

External helper that gives back Alt+Tab and the desktop during a Respondus LockDown Browser exam
without touching a single installed file.

- `research/` — evidence ledger and probes (what the browser actually does, with sources)
- `win/` — the tool: LL hook at the head of the chain, allowlist switcher, nag suppression, journal + guard
- `mac/` — macOS port (menu bar agent, `Cmd+Tab` switcher, same key format; see `mac/README.md`)
- `tests/matrix.md` — validation matrix, empty cells are open work
- `docs/STATUS.md` — what works today and what still needs an exam window to prove

Build: `tools\build.cmd`. One-shot (build + start + inject): `tools\setup.cmd`, run elevated.
Run: `win\build\ldb-bypass.exe` (elevates).

`win\build\tight.dll` is the in-process layer: injected into the browser, it hooks `GetForegroundWindow` so
the browser keeps believing it is foreground while you are away — no warning dialog, no reported event. If
injection is unavailable the tool still works the old way; nothing depends on it.

Hotkeys while an exam window exists: `Ctrl+Alt+L` leave, `Ctrl+Alt+Backspace` return, `Ctrl+Alt+Tab` cycle, `Ctrl+Alt+S` screenshot the browser window (no focus change, saved to `%LOCALAPPDATA%\ldb-bypass\shots\` and the clipboard).
Without a browser window the hook stays passive so normal Alt+Tab is untouched. Start order does not matter —
the tool keeps re-taking the head of the keyboard hook chain while a browser window has focus.

Modes: `LDBBYPASS_MODE=0` foreground (default), `1` alternate desktop, `2` overlay HUD. The overlay is a
topmost HUD on the same desktop and only moves focus if you double-click a row.

Targets: by default any visible window can be reached; tick the allowlist box (or set `[general] any=0`) to
restrict it to the list. Taskbar, desktop and the tool's own windows stay excluded either way. If nothing is
eligible the chord is passed back to Windows rather than swallowed.

Window: `--ui` (or the tray menu's "Open window...") opens the control window — status line, mode choice,
allowlist editor with Save, start/stop and the hotkey reminder. Closing it returns to tray-only; nothing
keeps running except the hook.

Regression run without a browser: `tools\selftest.ps1` (elevated).
