#pragma once
#include <windows.h>

namespace watchdog {

void Start();
void Stop();
bool ShouldRun();
void SetLdbWindow(HWND h);
HWND LdbWindow();
void NoteNagSeen(HWND h);

}  // namespace watchdog
