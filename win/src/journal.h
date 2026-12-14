#pragma once
#include <windows.h>
#include <string_view>
#include <vector>

// Everything we change in the session gets recorded here first, so a crash, a
// kill, or a plain --uninstall can always put the machine back.
namespace journal {

void Reset();
void SetStatePath(std::wstring_view path);
void HooksInstalled(bool on);
void TaskbarHidden(HWND bar);
void NagHidden(HWND dlg);
void DesktopSwitched(bool away);
void Note(const wchar_t* fmt, ...);

void RestoreAll();                              // idempotent; safe from any thread
void RestoreFromFile(std::wstring_view path);   // after a kill: state file -> restore
void DumpTo(void (*sink)(const wchar_t*));

}  // namespace journal
