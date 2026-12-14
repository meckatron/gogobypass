#include "journal.h"
#include "log.h"
#include "util.h"
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <string>

namespace {
std::mutex g_mtx;
bool g_hooks = false;
bool g_away = false;
std::vector<HWND> g_hiddenBars;
std::vector<HWND> g_hiddenNags;
std::wstring g_statePath;

// persisted copy, so a killed process can still be cleaned up by the guard or by --uninstall
void Rewrite() {
    if (g_statePath.empty()) return;
    FILE* f = nullptr;
    if (_wfopen_s(&f, g_statePath.c_str(), L"w") != 0 || !f) return;
    if (g_away) std::fwprintf(f, L"DESKTOP=1\n");
    for (HWND h : g_hiddenBars) std::fwprintf(f, L"BAR=%llu\n", (unsigned long long)(uintptr_t)h);
    for (HWND h : g_hiddenNags) std::fwprintf(f, L"NAG=%llu\n", (unsigned long long)(uintptr_t)h);
    std::fclose(f);
}

void ShowIfWindow(HWND h, const wchar_t* what) {
    if (h && ::IsWindow(h) && !::IsWindowVisible(h)) {
        ::ShowWindow(h, SW_SHOWNOACTIVATE);
        logx::Fmt(L"restore: showed %s 0x%p", what, (void*)h);
    }
}

void SwitchBackToDefault() {
    HDESK cur = ::OpenInputDesktop(0, FALSE, 0x01FF);
    if (cur) {
        wchar_t name[128]{};
        ::GetUserObjectInformationW(cur, UOI_NAME, name, sizeof name, nullptr);
        ::CloseDesktop(cur);
        if (::_wcsicmp(name, L"Default") == 0) {
            logx::Line(L"restore: already on Default");
            return;
        }
    }
    HDESK def = ::OpenDesktopW(L"Default", 0, FALSE, 0x01FF);
    if (!def) {
        logx::Fmt(L"restore: OpenDesktop(Default) failed %lu", ::GetLastError());
        return;
    }
    logx::Fmt(L"restore: SwitchDesktop(Default) = %d", ::SwitchDesktop(def));
    ::CloseDesktop(def);
}
}  // namespace

namespace journal {

void Reset() {
    std::lock_guard lock(g_mtx);
    g_hooks = false;
    g_away = false;
    g_hiddenBars.clear();
    g_hiddenNags.clear();
}

void HooksInstalled(bool on) {
    std::lock_guard lock(g_mtx);
    g_hooks = on;
}

void TaskbarHidden(HWND bar) {
    std::lock_guard lock(g_mtx);
    if (bar) g_hiddenBars.push_back(bar);
    Rewrite();
}

void NagHidden(HWND dlg) {
    std::lock_guard lock(g_mtx);
    if (dlg) g_hiddenNags.push_back(dlg);
    Rewrite();
}

void DesktopSwitched(bool away) {
    std::lock_guard lock(g_mtx);
    g_away = away;
    Rewrite();
}

void SetStatePath(std::wstring_view path) {
    std::lock_guard lock(g_mtx);
    g_statePath = path;
}

void Note(const wchar_t* fmt, ...) {
    wchar_t b[512]{};
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf_s(b, std::size(b), _TRUNCATE, fmt, ap);
    va_end(ap);
    logx::Fmt(L"journal: %s", b);
}

void RestoreAll() {
    bool away = false;
    {
        std::lock_guard lock(g_mtx);
        away = g_away;
        g_away = false;
    }
    if (away) SwitchBackToDefault();
    std::vector<HWND> bars, nags;
    {
        std::lock_guard lock(g_mtx);
        bars = g_hiddenBars;
        nags = g_hiddenNags;
        g_hiddenBars.clear();
        g_hiddenNags.clear();
        Rewrite();
    }
    for (HWND h : bars) ShowIfWindow(h, L"taskbar");
    for (HWND h : nags) ShowIfWindow(h, L"nag dialog");
    if (g_hooks) logx::Line(L"restore: hooks still flagged installed (owner unhooks)");
}

void RestoreFromFile(std::wstring_view path) {
    SetStatePath(std::wstring(path));
    FILE* f = nullptr;
    if (_wfopen_s(&f, std::wstring(path).c_str(), L"r") != 0 || !f) {
        logx::Line(L"guard: no state file");
        return;
    }
    wchar_t line[128]{};
    while (std::fgetws(line, (int)std::size(line), f)) {
        const std::wstring s(line);
        const size_t eq = s.find(L'=');
        if (eq == std::wstring::npos) continue;
        const std::wstring k = s.substr(0, eq);
        const unsigned long long v = std::wcstoull(s.c_str() + eq + 1, nullptr, 10);
        if (k == L"DESKTOP") {
            DesktopSwitched(true);
        } else if (k == L"BAR") {
            TaskbarHidden((HWND)(uintptr_t)v);
        } else if (k == L"NAG") {
            NagHidden((HWND)(uintptr_t)v);
        }
    }
    std::fclose(f);
    RestoreAll();
}

void DumpTo(void (*sink)(const wchar_t*)) {
    std::lock_guard lock(g_mtx);
    wchar_t b[256]{};
    _snwprintf_s(b, std::size(b), _TRUNCATE, L"hooks=%d away=%d bars=%zu nags=%zu", g_hooks ? 1 : 0,
                 g_away ? 1 : 0, g_hiddenBars.size(), g_hiddenNags.size());
    sink(b);
}

}  // namespace journal
