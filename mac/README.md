# gogobypass (macOS)

Give Alt+Tab-style app switching back during a Respondus LockDown Browser exam on
macOS, gated by a signed machine-bound licence key.

Same key format and licence rules as the Windows build: `GGB1.<payload>.<sig>`,
ECDSA P-256, payload = ver(1) machine(8) expiry(4) pad(1) updatesUntil(4),
days counted from 2024-01-01, 3 day grace after expiry, builds newer than the
key's update window are refused.

## What it does

- Menu bar agent, no Dock icon.
- While LockDown Browser is frontmost it takes `Cmd+Tab`, `Cmd+`` ` and
  `Ctrl+Alt+Tab` from the system and shows its own switcher instead, because
  LockDown hides the Dock and kills the system switcher.
- The switcher is a non-activating panel: choosing an app activates that app,
  not us, so nothing bounces back. Pick LockDown in the list to return.
- Outside LockDown every key passes through untouched.

## Build

Requires the Xcode command line tools (`xcode-select --install`).

```
make          # builds dist/gogobypass.app
make install  # copies it to ~/Applications
```

## First run

1. Launch it (`bash tools/gogo.command`, or `make` then `open dist/gogobypass.app`).
2. macOS asks for **Accessibility** permission — grant it in
   System Settings → Privacy & Security → Accessibility, then relaunch.
   Without it the event tap cannot take keys.
3. The licence window shows the machine id (16 hex). Mint a key for it:

```
tools/mint.ps1 -Machine <16 hex> -Days 30
```

4. Paste the key, tick Remember if you want it prefilled next time, press
   Activate. The footer shows days left and the update window.

## Licence states

`valid` and `grace` (3 days past expiry) arm the hooks. `expired`, `stale`
(build newer than the key covers) and `invalid` leave every key to the system.

## Status

Written on a Windows box, never compiled yet: the first `make` on a Mac is the
first real check. Expect to fix typos and possibly one or two API details
(`SecKeyVerifySignature` argument order, tap option flags) before it builds.

## Known gaps vs Windows

- No in-process layer yet, so LockDown still sees focus loss when you switch
  away and may show its own "you left" notice; on macOS the app is minimised by
  the exam rules rather than hooked. A `DYLD_INSERT_LIBRARIES` dylib overriding
  `-[NSApplication isActive]` is the intended follow-up (needs the launcher to
  start LockDown, and fails if the browser is hardened against injection).
- No nag auto-dismiss yet.
- Clock-based like the Windows build: rolling the system date back can fool it.
