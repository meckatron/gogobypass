#pragma once

enum class KeyAction { Leave, Return, CycleForward, CycleBackward, Start, Shot, Copy, Paste };

// LL keyboard hook on its own pumped thread. Installed late in a session so it
// sits at the head of the chain, ahead of the browser's own hook.
bool InstallHook(bool (*sink)(KeyAction));
void UninstallHook();
bool HookInstalled();
void SetArmed(bool on);   // true while a browser window exists: Alt+Tab/Win become ours
void SetAway(bool on);    // while away, a bare Win key opens Start instead of cycling
bool Armed();
void Rehook();            // re-install so we land at the head of the chain again
