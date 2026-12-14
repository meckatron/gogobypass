#pragma once
#include <windows.h>
#include <vector>

namespace nag {

std::vector<HWND> FindNags();      // LDB "return to the test" dialogs, visible or not
void HideNags();
void RestoreNags();

// the "you are NOT permitted to switch away" warning: dismiss it and count it
bool DismissWarning();
int WarningCount();

HWND FindMainTaskbar();
std::vector<HWND> FindTaskbars();
void SetTaskbarVisible(bool visible);   // records into the journal itself
void EnsureTaskbarShown();              // re-assert while away: the browser hides it again

}  // namespace nag
