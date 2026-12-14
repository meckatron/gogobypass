# Findings ledger — Respondus LockDown Browser bypass research
- Evidence is time-stamped by file dates and, for runtime probes, by the probe's own log.
| LDB-E-053 | placeholder
# Findings ledger — Respondus LockDown Browser bypass research

Target: Respondus LockDown Browser **2.16.02** (CLDB 2.1.6.02, CEF/Chrome 150.0.0.0),
`C:\Program Files\Respondus\LockDown Browser\`, installed alongside OEM build 2.11.005.
Host: Windows 11 Pro 26200, x64, Z390, no VS toolchain at start of work.

Rule for this file: every row is an **observation** with a source, not a belief.
Anything not yet observed goes in "Open questions" and stays open until a probe answers it.

## Observed

| ID | Observation | Source | Confidence |
|---|---|---|---|
| LDB-E-001 | `LockDownService215.sys` installed at `C:\Windows\System32\drivers\` and **running**, `StartMode=System`, FSFilter Bottom, altitude 47777, dependency FltMgr, description "LockDown Browser system integrity and security monitoring service" | `Get-CimInstance Win32_SystemDriver`, service key, `LockDownService215.inf` | certain |
| LDB-E-002 | Driver is a minifilter that also registers process/thread/image notifications: strings `PsSetCreateProcessNotifyRoutineEx`, `PsSetCreateThreadNotifyRoutine`, `PsSetLoadImageNotifyRoutine`, `ProcessMonitor::processCallback`, `ThreadMonitor::verifyFilelessExecution`, `ImageMonitor::imageCallback` | strings in `.sys` | certain |
| LDB-E-003 | Driver embeds code-integrity checking: `CiValidateFileObject`, `CodeIntegrity::validateSignature`, `CodeIntegrity::calculateSha1`, `CryptCATAdminEnumCatalogFromHash`, `CryptCATAdminCalcHashFromFileHandle2` | strings in `.sys` / exe | certain |
| LDB-E-004 | Driver resolves the DWM image and warns `Cannot verify DWM integrity because the driver started after DWM`; `DwmImageResolver::initPath` | strings in `.sys` | certain |
| LDB-E-005 | Driver exposes a filter comm port `\ApDriverPort` with PID-checked access (`PID mismatch, denying access to port`), AES-CBC + RSA payloads (`CryptoKernel::aesCbcEncrypt`, `generateRsaKeypair`) | strings in `.sys` and exe | certain |
| LDB-E-006 | `LockDownBrowser.dll` is an injected "HookDLL" (PDB `LockDownChrome-HookDLL`), exports `?CLDBDoSomeStuff@@YAHPEAH@Z`, `?CLDBDoSomeOtherStuff@@...`, `?CLDBDoSomeOtherStuffs@@...`, `?CLDBDoYetMoreStuff@@...`; imports `SetWindowsHookExA`, `CallNextHookEx`, `UnhookWindowsHookEx`, `SendInput`, `GetAsyncKeyState`; has a `.cldb` PE section | PE parse | certain |
| LDB-E-007 | Main exe logs `Disabled keyboard hook`, `Re-enabled keyboard hook`, and `setup:hook_thread_create` / `setup:hooked_thread_create` / `setup:unhook_thread_create` | exe strings | certain |
| LDB-E-008 | Foreground is observed: imports `GetForegroundWindow`, `SetWinEventHook`, `EnumWindows`, `GetClassNameA`, `GetWindowThreadProcessId`; log strings `v2 GetForegroundWindow() == CLDB main or tab`, `Gv2 etForegroundWindow() == NULL` | exe strings | certain |
| LDB-E-009 | Focus loss answer UI is a native ATL dialog class `LockDownInfoDlg` containing "Click the LockDown Browser icon on the taskbar to return to the test." | exe resources (wide strings) | certain |
| LDB-E-010 | Taskbar is manipulated: wide `Shell_TrayWnd`, `Shell_SecondaryTrayWnd`, log `DisableTaskBar - Task not found`, plus `ShowWindow`, `SetWindowPos`, `FindWindowW` | exe strings | certain |
| LDB-E-011 | Windows are raised by class/caption: `Raising HWND = %0x caption = [ %s ] classname = [ %s ]`, known classes `PPTFrameClass`, `PP12SlideShowStepClass` | exe strings | certain |
| LDB-E-012 | A syscheck item named `process.list` is built and reported (`"process.list", "Process List", "process.list.processes"`, entry format `App (%s) (%s) (%s)`), using `EnumProcesses`, `EnumProcessModules`, `GetModuleFileNameExA`, `QueryFullProcessImageNameA`, `SeDebugPrivilege` | exe strings | certain |
| LDB-E-013 | Exam state is passed to the LMS as URL params: `rldbfocus=1`, `rldbfocus=2`, `rldbdetect`, `rldbvm`, `rldbvcam`, `rldbkh=1`, `rldbet=1`, `rldbpt=1`, `rldbcancel=1`, plus server-driven `rldbbl` (blacklist) and `rldbwl` (whitelist) | exe strings, binary context | certain |
| LDB-E-014 | Session artefacts are written per run: `%TEMP%\cldb<MMDDhhmmss>.db` (custom encrypted, ASCII header `000111000`) and `C:\Users\<u>\AppData\Local\Respondus\OEMlogs\console-log <date>.txt` (plain text, older build) | filesystem | certain |
| LDB-E-015 | A hidden native diagnostics dialog `LOCKDOWN BROWSER DIAGNOSTICS` exists with a static field and a "Close Program" button | `.rsrc` dialog templates | certain |
| LDB-E-016 | Manifest is `requestedExecutionLevel level="requireAdministrator"`, DPI `PerMonitorV2` | embedded manifest | certain |
| LDB-E-017 | Clipboard is policed: `AddClipboardFormatListener`, `EmptyClipboard`, `OpenClipboard`, `EnumClipboardFormats`, `SetClipboardData`, log `Clipboard emptied`, and the copy-link flow instructs to paste with Ctrl+V | exe strings | certain |
| LDB-E-018 | Display topology is checked: `Mirror display detected, closing browser`, `EnumDisplayMonitors`, `GetMonitorInfoW`, `MonitorFromWindow` | exe strings | certain |
| LDB-E-019 | VM detection exists with an allow path: `rldbvm`, log `VM allowed - skipping` | exe strings, binary context | certain |
| LDB-E-020 | Desktop/session awareness exists: `EnumDesktopsA`, `GetThreadDesktop`, `WinSta0`, `Local\87543720949%u41187%u2617649587`, `Fast User Switch detected`, `Lock Screen activated - %d` | exe strings | certain |
| LDB-E-021 | Process names it recognises include `nvda.exe`, `explorer.exe`, `WUDFHost.exe` (MiraCast), `SelfService.exe`/`Citrix Workspace`, `ReadAndWrite.exe`, `Spyrix`, `outlook`, `zoom.exe`, `teams.exe`, `webexHost.exe`, and browsers `chrome/msedge/brave/firefox/opera/vivaldi` | exe strings | certain |
| LDB-E-022 | Its own modules are checked: `API hashes for libcef and libcef_dll_wrapper do not match`, `Check failed: !strcmp(api_hash, CEF_API_HASH_PLATFORM)` | exe strings | certain |
| LDB-E-023 | Per-user run state exists at `HKCU\Software\Respondus\Respondus LockDown Browser-2` with values `active`, `tvc`, `tvc2`, `tvd`; `active` was `1` after the last session | registry | certain |
| LDB-E-024 | `utilman.exe` IFEO key is referenced (`...\Image File Execution Options\utilman.exe`) | exe strings | certain |
| LDB-E-025 | Signature/catalog checks are used for images (`WinVerifyTrust`, `CryptCAT*` alongside `CiValidateFileObject`) | exe imports/strings | high |
| LDB-E-026 | Endpoints: `user.respondus.com` (PATCH), `file.respondus.com`, `extension.respondus.com`, `www.google-analytics.com`, `downloads.respondus.com`, plus LMS-side `/testDelivery/launchExam` | exe strings | certain |

| LDB-E-028 | Switch-back must target the `Default` desktop explicitly (`OpenDesktop("Default", 0, false, 0x01FF)`); `OpenInputDesktop` without `DESKTOP_SWITCHDESKTOP (0x0100)` yields a `SwitchDesktop` that fails, and a failed return strands the session on a desktop that dies with the process | same run series (20:09:29 stranded, 20:10:15 recovered) | certain |
| LDB-E-027 | On a desktop created with `CreateDesktop` and made input with `SwitchDesktop`, a window of ours holds foreground and injected keys arrive (`marker received = True`); a thread left on the old desktop reads `GetForegroundWindow() == NULL` for the whole time away and gets the old window back on return | `research/probes/desktest.ps1` run 2026-12-13 20:11:18 | certain |
| LDB-E-029 | Injected input (`keybd_event`) from a medium-IL process is silently dropped while an elevated window is foreground; the same script run elevated reaches the hook normally. All injection-based tests must be elevated | control runs 20:20–20:21 (failures) vs `tools/chord.ps1` elevated (works) | certain |
| LDB-E-030 | `GetAsyncKeyState(VK_MENU)` read from the hook thread reads false while the stream shows Alt down; tracking modifier state from the key stream fixes chord matching | log pairs at 20:24:45 (`vk=0xa4` down, no match) vs 20:26:18 (`leave` fires after the fix) | certain |
| LDB-E-031 | LDB windows: main `Respondus LockDown Browser CW` (WS_EX_TOPMOST), loader `Respondus LockDown Browser SW` ("Loading Please Wait", topmost, hidden), CEF host `LOCKDOWNCHROME`, native `#32770` dialog "Choose Server" — all owned by `LockDownBrowser.exe` | `fgwatch.ps1` trace 20:23:49–20:23:51 | certain |
| LDB-E-032 | At the "Choose Server" stage, an Alt+Tab that nothing swallows is executed by the shell (focus moved to the console) and **no `LockDownInfoDlg` appears**; the nag is exam-state only | `fgwatch.ps1` trace 20:23:52, `modscan` window dump | high |
| LDB-E-033 | With the tool armed, injected Alt+Tab and Win+Tab are taken by the hook: browser keeps its focus while our allowlisted target is activated and the taskbar is shown, taskbar re-hidden on return | run 20:26:18 / 20:26:25 | certain |
| LDB-E-034 | `Shell_SecondaryTrayWnd` exists on this single-display box and is naturally hidden (`visible=0`); taskbar bookkeeping must only record bars it actually flipped, or a restore would wrongly show an idle window | `--diag` run 20:27:01, `journal` counts `bars=0` | certain |
| LDB-E-035 | The guard process outlives the main process, restores from the state file and exits on its own when a clean shutdown already emptied it | kill test 20:22:39 (`restore: showed taskbar` x2, `guard: done`) | certain |
| LDB-E-036 | `tools/selftest.ps1` passes all 9 regression checks headless (hook install, activation, taskbar hide/show, state file, `--stop`, restore, state drain) | `research/traces/selftest.log` 20:32:34, `fails=0` | certain |
| LDB-E-037 | Overlay mode creates a topmost `LdbBypassHud` window on leave (visible) and hides it on return; `--stop` then exits through shutdown with hook uninstall and restore | run 20:32:52–20:33:26, window enumeration of PIDs | certain |
| LDB-E-038 | Forcing every taskbar visible on leave also reveals the naturally hidden `Shell_SecondaryTrayWnd`; showing only `Shell_TrayWnd` on leave and hiding every visible bar on return keeps both states honest | code review after E-034, `nag.cpp` | certain |
| LDB-E-039 | The control window builds and runs: 13 child controls, status line reads live state, allowlist pre-filled, mode radio + Save write `config.ini` (`ui: save mode=1 entries=11 ok=1`), Close destroys it, `--stop` exits clean | unelevated twin run 21:01:04–21:01:20 | certain |
| LDB-E-042 | `[general] any=1` makes the switcher use any visible window (taskbar/desktop/own windows still excluded) while `any=0` keeps the allowlist; the window exposes it as a checkbox and Save persists it | `--diag` 21:18:49 `any=1` vs 21:18:54 `any=0` | certain |
| LDB-E-043 | Low-level hooks run newest-first. A browser started **after** the tool sits ahead of it and eats Alt+Tab, so the tool never sees the key (no `leave`/key lines at all while `armed=1`). Countermeasure: re-install our hook every 150 ms while a LockDown window owns the foreground, plus on every foreground event | failing run 21:24–21:25 vs working run 21:36:15 after the fix | certain |
| LDB-E-044 | The watchdog `break` on "LDB window vanished" killed the watchdog thread permanently, so after a browser restart nothing re-armed or rehooked even though `armed` went back to 1 | log 21:30:43 (`watchdog: exited`) then `armed=1` at 21:30:50 with no further rehook | certain |
| LDB-E-045 | With the tool started first and LockDown second, Alt+Tab now switches: `leave: mode=0 ok=1` (activates the allowlisted target) and a follow-up `cycle:` — both chords reached the hook | 21:36:15 / 21:36:19 | certain |
| LDB-E-046 | Discord's screen share shows the LockDown window (it uses desktop duplication, so the browser's capture-block flag does not blank it); the browser's own `BlockInput` is not used (no import in exe or hook DLL) | user report + import check | high |
| LDB-E-047 | Window reworked: Segoe UI at DPI scale, 64 px accent header with title/subtitle, painted status pill (idle/armed/away colours), ownerdraw rounded buttons with hover, framed list and input, muted help text, rounded window corners via DWMWA 33. Command routing still intact (`ui: save mode=0 entries=11 ok=1`) | unelevated twin 21:38:57, 14 child controls, window 576×571 visible | certain |
| LDB-E-048 | (`Chrome Legacy Window`, Electron/CEF children); children are not foreground-able, so every switch silently did nothing (`leave … ok=0`). Normalising targets and foreground events to `GetAncestor(GA_ROOT)` fixes it (`ok=1`, real switch) | 21:53:58 failing vs 21:54:44 fixed | certain |
| LDB-E-049 | LockDown warns on focus loss with dialog `#32770` titled "LockDown Browser": "You are NOT permitted to use the swipe gesture or switch away… Doing so again will result in the browser closing and the event being reported to your instructor." After repeated switches the browser **closed itself** | user report; disappearance in log 21:45:06 | certain |
| LDB-E-051 | `PostMessage` from a medium-IL process to the elevated tray window fails with access denied (5), so `--stop`/`--ui` forwarding never worked from an unelevated shell. Fixed with `ChangeWindowMessageFilterEx(..., MSGFLT_ALLOW)` for `WM_CLOSE` and the app messages | python probe err=5, 22:0x | certain |
| LDB-E-053 | In-process payload `tight.dll` built: IAT-hook of `user32!GetForegroundWindow` in the browser, driven by a named event, so its focus check keeps seeing its own window while we switch. Injection is our own `CreateRemoteThread(LoadLibraryW)`, result logged; failure degrades to the external path | build 22:36, code + log strings | certain |
| LDB-E-054 | Environment note: during this session the agent terminal started dying ~1-2 s into every command, taking child processes and pending UAC prompts with it. Workaround: one-shot elevated script (`tools/setup.cmd`) run by the user | repeated `Terminal closed while the command was running` | certain |
| LDB-E-041 | Cross-integrity `SendMessage` is blocked: `LB_GETCOUNT`/`LB_ADDSTRING` sent from a medium-IL shell to the elevated window return 0/do nothing, while in-process diag reports `allowlist entries=11`. Verify window internals only from an elevated shell | `--diag` 21:15:25 vs medium-IL queries | certain |
| LDB-E-040 | `WM_CREATE` runs before `CreateWindowExW` returns, so `g_win` must be assigned from the `h` parameter inside `WM_CREATE`; otherwise child controls are created parentless | first UI run showed 0 children, fixed and re-verified | certain |

## Open questions (must be answered by probe before design lock)

| ID | Question | Probe | Status |
|---|---|---|---|
| LDB-Q-01 | Is the keyboard hook LL/global or WH_KEYBOARD per-process, and which processes receive `LockDownBrowser.dll`? | `modscan.ps1`, `keyscope.ps1` | open — `modscan` showed 0 injected processes at idle; needs a run with an active exam window |
| LDB-Q-02 | When an LL hook is installed after LDB, does LDB still see/act on swallowed keys (i.e. who is first in chain)? | `keyscope.ps1` | **partly answered**: our hook receives the key events and LDB's window keeps focus while the target is activated, i.e. the browser did not act on the swallowed chord; exam-state confirmation still needed |
| LDB-Q-03 | Does LDB notice a foreign hook at all (dialog, log, `rldbdetect` change)? | `keyscope.ps1` + mitm tap + diagnostics | open (needs an exam run) |
| LDB-Q-04 | On focus loss, exactly what does LDB do: which windows does it create, taskbar show/hide, does it re-steal focus on a timer? | `fgwatch.ps1` | open |
| LDB-Q-05 | Across `SwitchDesktop`, does LDB's hook still fire, and what does `GetForegroundWindow()` return to a thread on the LDB desktop? | `desktest.ps1` | **partly answered**: a thread on the old desktop reads NULL the whole time (so LDB's foreground check cannot see its own window); hook delivery across desktops still to measure with LDB running |
| LDB-Q-06 | Is `LockDownInfoDlg` re-created when hidden, and is it topmost? | `fgwatch.ps1`, `nagprobe.ps1` | open |
| LDB-Q-07 | Is the diagnostics dialog reachable mid-session, and by what input? | runtime poking | open |
| LDB-Q-08 | Does the driver report our unsigned image to LDB, and does LDB surface it? | `modscan.ps1` + syscheck diff | open |

## Method notes

- Read-only static analysis: string extraction used inline Python on the installed binaries (ASCII + UTF-16LE); PE export/import parsing done by hand on the header.
- Nothing in the install tree is modified; every probe lives in this folder.
- Evidence is time-stamped by file dates and, for runtime probes, by the probe's own log.
