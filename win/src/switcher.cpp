#include "switcher.h"
#include "log.h"
#include "util.h"
#include <algorithm>
#include <atomic>
#include <fstream>
#include <mutex>

namespace {
std::mutex g_mtx;
std::vector<HWND> g_mru;          // most recent first
std::vector<std::wstring> g_allow;  // image name suffixes
DWORD g_self = ::GetCurrentProcessId();
int g_cursor = -1;
bool g_any = true;   // filter off by default: Alt+Tab should reach everything until the list is wanted
bool g_cycling = false;
std::atomic<bool> g_has{false};

bool SkipClass(std::wstring_view cls) {
    return cls == L"Progman" || cls == L"WorkerW" || cls == L"Shell_TrayWnd" ||
           cls == L"Shell_SecondaryTrayWnd" || cls.find(L"LdbBypass") != std::wstring_view::npos;
}

bool AllowedImage(std::wstring_view image);

bool Usable(HWND h) {
    if (!h || !::IsWindow(h) || !::IsWindowVisible(h) || ::GetAncestor(h, GA_ROOT) != h) return false;
    return u::PidOf(h) != g_self && !switcher::IsLdbWindow(h) && !SkipClass(u::ClassOf(h)) &&
           !u::IsShellSurface(h) && AllowedImage(u::ImageOf(u::PidOf(h)));
}

bool AllowedImage(std::wstring_view image) {
    if (g_any) return true;
    return std::ranges::any_of(g_allow, [&](const std::wstring& s) { return u::EndsWithNoCase(image, s); });
}

void SeedAllow() {
    for (const wchar_t* n : {L"notepad.exe", L"chrome.exe", L"msedge.exe", L"firefox.exe",
                             L"explorer.exe", L"winword.exe", L"excel.exe", L"code.exe",
                             L"cmd.exe", L"powershell.exe", L"windowsterminal.exe"})
        g_allow.emplace_back(n);
}
}  // namespace

namespace switcher {

void LoadConfig(const std::wstring& iniPath) {
    std::lock_guard lock(g_mtx);
    g_allow.clear();
    g_any = true;
    SeedAllow();
    std::wifstream f(iniPath);
    if (!f) return;
    std::wstring line;
    bool inAllow = false;
    bool inGeneral = false;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == L'\r') line.pop_back();
        if (line.empty() || line[0] == L';') continue;
        if (line[0] == L'[') {
            inAllow = line == L"[allow]";
            inGeneral = line == L"[general]";
            continue;
        }
        if (inGeneral && line.rfind(L"any", 0) == 0) {
            g_any = line.find(L'1') != std::wstring::npos;
            continue;
        }
        if (inAllow) {
            const bool dup = std::ranges::any_of(g_allow, [&](const std::wstring& s) {
                return _wcsicmp(s.c_str(), line.c_str()) == 0;
            });
            if (!dup) g_allow.push_back(line);
        }
    }
}

void SetAnyWindow(bool on) {
    std::lock_guard lock(g_mtx);
    g_any = on;
}

bool AnyWindow() {
    std::lock_guard lock(g_mtx);
    return g_any;
}

std::vector<std::wstring> AllowedList() {
    std::lock_guard lock(g_mtx);
    return g_allow;
}

bool IsLdbWindow(HWND h) {
    if (!h) return false;
    const std::wstring cls = u::ClassOf(h);
    if (cls.find(L"LockDown") != std::wstring::npos) return true;
    return u::EndsWithNoCase(u::ImageOf(u::PidOf(h)), L"LockDownBrowser.exe");
}

void NoteForeground(HWND h) {
    if (!h || IsLdbWindow(h)) return;
    std::lock_guard lock(g_mtx);
    const bool known = std::ranges::find(g_mru, h) != g_mru.end();
    if (g_cycling) {
        // while walking the list, keep the order stable so the cursor means something
        if (!known) {
            g_mru.push_back(h);
            if (g_mru.size() > 32) g_mru.resize(32);
        }
        return;
    }
    g_mru.erase(std::remove(g_mru.begin(), g_mru.end(), h), g_mru.end());
    g_mru.insert(g_mru.begin(), h);
    if (g_mru.size() > 32) g_mru.resize(32);
    g_cursor = -1;
}

void SetCycling(bool on) {
    std::lock_guard lock(g_mtx);
    g_cycling = on;
    if (!on) g_cursor = -1;
}

void ResetCursor() {
    std::lock_guard lock(g_mtx);
    g_cursor = -1;
}

void Forget(HWND h) {
    std::lock_guard lock(g_mtx);
    g_mru.erase(std::remove(g_mru.begin(), g_mru.end(), h), g_mru.end());
}

std::vector<HWND> Targets() {
    std::lock_guard lock(g_mtx);
    std::vector<HWND> out;
    for (HWND h : g_mru)
        if (Usable(h)) out.push_back(h);
    if (out.empty())
        for (HWND h : u::TopLevelWindows())
            if (Usable(h)) out.push_back(h);
    g_has = !out.empty();
    return out;
}

bool HasTarget() { return g_has; }

void RefreshTargets() { (void)Targets(); }

HWND PickTarget(int direction) {
    std::lock_guard lock(g_mtx);
    auto usable = [](HWND h) {
        return h && ::IsWindow(h) && ::IsWindowVisible(h) && ::GetAncestor(h, GA_ROOT) == h &&
               u::PidOf(h) != g_self && !IsLdbWindow(h) && !SkipClass(u::ClassOf(h)) &&
               !u::IsShellSurface(h) && AllowedImage(u::ImageOf(u::PidOf(h)));
    };
    if (g_mru.empty()) {
        for (HWND h : u::TopLevelWindows())
            if (usable(h)) g_mru.push_back(h);
    }
    const int n = (int)g_mru.size();
    if (n == 0) return nullptr;
    const int step = direction >= 0 ? 1 : -1;
    for (int i = 0; i < n; ++i) {
        g_cursor = ((g_cursor + step) % n + n) % n;
        if (usable(g_mru[(size_t)g_cursor])) return g_mru[(size_t)g_cursor];
    }
    return nullptr;
}

}  // namespace switcher
