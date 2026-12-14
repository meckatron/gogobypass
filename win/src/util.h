#pragma once
#include <windows.h>
#include <string>
#include <string_view>
#include <vector>

namespace u {

inline std::string Narrow(std::wstring_view w) {
    if (w.empty()) return {};
    int n = ::WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

inline std::wstring Wide(std::string_view s) {
    if (s.empty()) return {};
    int n = ::MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

inline std::wstring ClassOf(HWND h) {
    wchar_t b[256]{};
    ::GetClassNameW(h, b, 256);
    return b;
}

inline std::wstring TitleOf(HWND h) {
    wchar_t b[512]{};
    ::GetWindowTextW(h, b, 512);
    return b;
}

inline DWORD PidOf(HWND h) {
    DWORD pid = 0;
    ::GetWindowThreadProcessId(h, &pid);
    return pid;
}

std::wstring ImageOf(DWORD pid);
bool IsElevated();
std::wstring ExeDir();
std::wstring DataDir();
std::wstring JoinPath(std::wstring_view a, std::wstring_view b);
bool EndsWithNoCase(std::wstring_view s, std::wstring_view suffix);

HWND ForegroundWindow();

// Start, Search, task view, tray: shell surfaces that steal focus back and are
// useless as switch targets
bool IsShellSurface(HWND h);
bool ActivateWindow(HWND target);
std::vector<HWND> TopLevelWindows();
bool IsLockDownClass(std::wstring_view cls);

}  // namespace u
