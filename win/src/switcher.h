#pragma once
#include <windows.h>
#include <string>
#include <vector>

namespace switcher {

void LoadConfig(const std::wstring& iniPath);
std::vector<std::wstring> AllowedList();
void SetAnyWindow(bool on);
bool AnyWindow();
void SetCycling(bool on);
void NoteForeground(HWND h);          // called from the foreground event hook
void ResetCursor();
std::vector<HWND> Targets();          // current usable entries, MRU order
bool HasTarget();                     // cached: is there anything to switch to
void RefreshTargets();
HWND PickTarget(int direction);       // ±1 walks the list; nullptr when exhausted
bool IsLdbWindow(HWND h);
void Forget(HWND h);

}  // namespace switcher
