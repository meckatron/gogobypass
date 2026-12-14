#pragma once
#include <windows.h>

enum class ModeKind { Foreground, Desktop, Overlay };

// Leave/Return implementations. Both are expected to journal every change first.
struct LeaveState {
    HWND ldb = nullptr;
    HWND previous = nullptr;
};

bool LeaveForeground(const LeaveState& st);
bool ReturnForeground(const LeaveState& st);

bool InitDesktopMode();
bool LeaveDesktop(const LeaveState& st);
bool ReturnDesktop(const LeaveState& st);
void PumpDesktopWindow();
bool DesktopAway();

// overlay: topmost HUD on the same desktop, no focus change unless clicked
bool LeaveOverlay(const LeaveState& st);
bool ReturnOverlay(const LeaveState& st);
