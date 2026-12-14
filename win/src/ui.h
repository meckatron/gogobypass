#pragma once
#include <windows.h>
#include <string>

namespace ui {

constexpr wchar_t kUiClass[] = L"LdbBypassUi";
constexpr wchar_t kUiTitle[] = L"ldb-bypass";

bool Show(HINSTANCE inst);
bool Visible();
void Refresh();
void Note(const std::wstring& text);
void ShowLicence();
void OpenLicence();   // shows the window on the licence page
bool Licensed();      // true once this session passed the gate
void Close();
void OnCommand(WPARAM wparam, LPARAM lparam);
void OnTimer();
void Save();

}  // namespace ui
