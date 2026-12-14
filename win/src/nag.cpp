#include "nag.h"
#include "journal.h"
#include "log.h"
#include "util.h"
#include <string>
#include <utility>

namespace nag {

std::vector<HWND> FindNags() {
    std::vector<HWND> out;
    ::EnumWindows([](HWND h, LPARAM p) -> BOOL {
        auto* v = reinterpret_cast<std::vector<HWND>*>(p);
        const std::wstring cls = u::ClassOf(h);
        if (cls.find(L"LockDownInfoDlg") != std::wstring::npos) v->push_back(h);
        return TRUE;
    }, reinterpret_cast<LPARAM>(&out));
    return out;
}

void HideNags() {
    for (HWND h : FindNags()) {
        if (!::IsWindowVisible(h)) continue;
        ::ShowWindow(h, SW_HIDE);
        journal::NagHidden(h);
        logx::Fmt(L"nag: hid 0x%p [%s]", (void*)h, u::TitleOf(h).c_str());
    }
}

void RestoreNags() {
    for (HWND h : FindNags()) {
        if (h && ::IsWindow(h) && !::IsWindowVisible(h)) {
            ::ShowWindow(h, SW_SHOWNOACTIVATE);
            logx::Fmt(L"nag: restored 0x%p", (void*)h);
        }
    }
}

namespace {

int g_warnings = 0;

bool BodyHas(HWND dlg, const wchar_t* needle) {
    bool found = false;
    std::pair<const wchar_t*, bool*> ctx{needle, &found};
    ::EnumChildWindows(
        dlg,
        [](HWND c, LPARAM p) -> BOOL {
            auto* pair = reinterpret_cast<std::pair<const wchar_t*, bool*>*>(p);
            wchar_t t[600]{};
            ::GetWindowTextW(c, t, 600);
            if (wcsstr(t, pair->first)) *pair->second = true;
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&ctx));
    return found;
}

}  // namespace

bool DismissWarning() {
    HWND hit = nullptr;
    ::EnumWindows(
        [](HWND h, LPARAM p) -> BOOL {
            if (!::IsWindowVisible(h)) return TRUE;
            if (u::ClassOf(h) != L"#32770") return TRUE;
            const std::wstring title = u::TitleOf(h);
            if (title.find(L"LockDown Browser") == std::wstring::npos) return TRUE;
            if (!BodyHas(h, L"NOT permitted")) return TRUE;
            *reinterpret_cast<HWND*>(p) = h;
            return FALSE;
        },
        reinterpret_cast<LPARAM>(&hit));
    if (!hit) return false;
    ++g_warnings;
    HWND ok = ::GetDlgItem(hit, IDOK);
    if (!ok) ok = ::GetDlgItem(hit, IDCANCEL);
    if (ok) ::SendMessageW(ok, BM_CLICK, 0, 0);
    logx::Fmt(L"warn: dismissed 0x%p (count %d)", (void*)hit, g_warnings);
    return true;
}

int WarningCount() { return g_warnings; }

void EnsureTaskbarShown() {
    if (HWND bar = FindMainTaskbar())
        if (!::IsWindowVisible(bar)) ::ShowWindow(bar, SW_SHOWNOACTIVATE);
    for (HWND bar : FindTaskbars())
        if (!::IsWindowVisible(bar)) ::ShowWindow(bar, SW_SHOWNOACTIVATE);
}

HWND FindMainTaskbar() { return ::FindWindowW(L"Shell_TrayWnd", nullptr); }

std::vector<HWND> FindTaskbars() {
    std::vector<HWND> out;
    if (HWND main = FindMainTaskbar()) out.push_back(main);
    ::EnumWindows([](HWND h, LPARAM p) -> BOOL {
        auto* v = reinterpret_cast<std::vector<HWND>*>(p);
        if (u::ClassOf(h) == L"Shell_SecondaryTrayWnd") v->push_back(h);
        return TRUE;
    }, reinterpret_cast<LPARAM>(&out));
    return out;
}

void SetTaskbarVisible(bool visible) {
    if (visible) {
        // only the primary bar: a secondary bar may be hidden by design on this machine
        if (HWND main = FindMainTaskbar()) {
            if (!::IsWindowVisible(main)) {
                ::ShowWindow(main, SW_SHOWNOACTIVATE);
                logx::Fmt(L"taskbar: show 0x%p", (void*)main);
            }
        }
        return;
    }
    for (HWND bar : FindTaskbars()) {
        if (!::IsWindowVisible(bar)) continue;
        ::ShowWindow(bar, SW_HIDE);
        journal::TaskbarHidden(bar);
        logx::Fmt(L"taskbar: hide 0x%p", (void*)bar);
    }
}

}  // namespace nag
