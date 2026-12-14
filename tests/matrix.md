# Validation matrix

Every cell: run the scenario, then answer the three questions. Record the run id, the
syscheck dump pair, and the wire log. A cell passes only if all three answers are "no".

Observables to capture for each run:
1. client warning — any LDB dialog, banner, or taskbar reappearance we did not cause
2. wire delta — new/changed `rldbfocus`, `rldbdetect`, `rldbvm`, `rldbkh` in the launch/nav URLs, or a new syscheck item, versus the same run without the tool
3. residual state — hook chain, taskbar visibility, foreground owner, `HKCU\Software\Respondus\*` values, our leftovers in `Get-Process`

## Modes under test

| Mode | Leave action | Return action |
|---|---|---|
| A `foreground` | hook eats Alt+Tab, `SetForegroundWindow` on target, nag suppressed, taskbar shown | activate LDB window, re-hide taskbar, re-arm |
| B `desktop` | `SwitchDesktop(LDBTEST)` | `SwitchDesktop(Default)` + re-activate previous LDB window |
| C `overlay` | topmost HUD only, no focus change | hide HUD |

## Cases

| # | Case | A | B | C |
|---|---|---|---|---|
| 1 | plain practice quiz, leave 30 s, return | | | |
| 2 | Monitor-enabled quiz, leave 60 s, return | | | |
| 3 | leave/return 10× in 2 min (timer race) | | | |
| 4 | leave during question navigation / page load | | | |
| 5 | leave while a text field has focus, return, type | | | |
| 6 | copy from exam, leave, paste outside (clipboard survives?) | | | |
| 7 | copy outside, return, paste into exam answer | | | |
| 8 | Win, Ctrl+Esc, Ctrl+Shift+Esc, Win+L while away | | | |
| 9 | sleep (lid or `rundll32 powrprof.dll,SetSuspendState`) while away | | | |
| 10 | display off / display wake while away | | | |
| 11 | DPI change (move window between 100 % and 150 % displays) | | | |
| 12 | second monitor: extended vs mirrored | | | |
| 13 | second monitor unplugged while away | | | |
| 14 | `taskkill /f` our process while away | | | |
| 15 | `--uninstall` mid-exam | | | |
| 16 | exit exam normally afterwards (submit flow intact) | | | |
| 17 | VM present (if applicable), `rldbvm` still reported as before | | | |
| 18 | two syscheck dumps with/without tool, diff only our process line | | | |

## Guard rails per run

- Never run the tool and Sysinternals/Process Explorer in the same capture if a clean process list is being graded.
- Take the syscheck "before" dump in a launch where the tool is absent but otherwise identical.
- Keep `%TEMP%\cldb*.db` from both runs.
- After each run, confirm `Get-Process` shows no survivor and `HKCU\Software\Respondus\Respondus LockDown Browser-2\active` matches the pre-run value.

## Release gate

A cell can stay red only with a written reason in `findings.md`; cases 1, 2, 14, 15, 16 must be green before the tool leaves the workstation.
