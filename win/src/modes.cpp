#include "modes.h"
#include "hook.h"
#include "journal.h"
#include "log.h"
#include "nag.h"
#include "switcher.h"
#include "util.h"
#include <atomic>
#include <thread>

namespace {
HWND g_pending = nullptr;
HWND PickPending() { return std::exchange(g_pending, nullptr); }
}  // namespace

// ---------------------------------------------------------------- foreground mode

bool LeaveForeground(const LeaveState& st) {
    (void)st;
    HWND target = switcher::PickTarget(+1);
    if (!target) {
        logx::Line(L"leave: no allowed target");
        return false;
    }
    nag::HideNags();
    nag::SetTaskbarVisible(true);
    const bool ok = u::ActivateWindow(target);
    logx::Fmt(L"leave: activated 0x%p [%s] ok=%d", (void*)target, u::TitleOf(target).c_str(), ok);
    return ok;
}

bool ReturnForeground(const LeaveState& st) {
    nag::RestoreNags();
    nag::SetTaskbarVisible(false);
    const bool ok = (st.ldb && ::IsWindow(st.ldb)) ? u::ActivateWindow(st.ldb) : false;
    logx::Fmt(L"return: ldb 0x%p ok=%d", (void*)st.ldb, ok);
    return ok;
}

// ---------------------------------------------------------------- desktop mode

namespace {

HDESK g_default = nullptr;
HDESK g_alt = nullptr;
HANDLE g_thread = nullptr;
DWORD g_threadId = 0;
HWND g_win = nullptr;
std::atomic<bool> g_stop{false};
std::atomic<bool> g_away{false};
std::vector<std::wstring> g_entries;

constexpr wchar_t kClass[] = L"LdbBypassDesk";

HDESK OpenDefault() { return ::OpenDesktopW(L"Default", 0, FALSE, 0x01FF); }

void BuildEntryList() {
    g_entries.clear();
    for (HWND h : u::TopLevelWindows()) {
        const std::wstring cls = u::ClassOf(h);
        if (cls.find(L"LockDown") != std::wstring::npos) continue;
        if (u::PidOf(h) == ::GetCurrentProcessId()) continue;
        std::wstring title = u::TitleOf(h);
        if (title.empty()) continue;
        g_entries.push_back(title);
        if (g_entries.size() >= 40) break;
    }
}

LRESULT CALLBACK DeskProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            ::CreateWindowExW(0, L"STATIC",
                              L"LockDown Browser is still running on its own desktop.\r\n"
                              L"Ctrl+Alt+Backspace returns, Ctrl+Alt+Tab cycles, double-click a row to jump.",
                              WS_CHILD | WS_VISIBLE, 20, 16, 720, 60, h, nullptr, nullptr, nullptr);
            HWND list = ::CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                                          WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY, 20, 90, 720, 420,
                                          h, (HMENU)1, nullptr, nullptr);
            for (const auto& e : g_entries) ::SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)e.c_str());
            return 0;
        }
        case WM_COMMAND:
            if (LOWORD(wp) == 1 && HIWORD(wp) == LBN_DBLCLK) {
                HWND list = (HWND)lp;
                const int sel = (int)::SendMessageW(list, LB_GETCURSEL, 0, 0);
                if (sel >= 0) {
                    wchar_t title[512]{};
                    ::SendMessageW(list, LB_GETTEXT, sel, (LPARAM)title);
                    for (HWND cand : u::TopLevelWindows())
                        if (u::TitleOf(cand) == title) { g_pending = cand; break; }
                    g_stop = true;
                }
            }
            return 0;
        case WM_CLOSE:
            g_stop = true;
            return 0;
    }
    return ::DefWindowProcW(h, msg, wp, lp);
}

void DeskThread() {
    g_threadId = ::GetCurrentThreadId();
    if (!::SetThreadDesktop(g_alt)) {
        logx::Fmt(L"desk: SetThreadDesktop failed %lu", ::GetLastError());
        return;
    }
    WNDCLASSEXW wc{sizeof wc};
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = DeskProc;
    wc.hInstance = ::GetModuleHandleW(nullptr);
    wc.hbrBackground = (HBRUSH)::GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = kClass;
    wc.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
    ::RegisterClassExW(&wc);
    g_win = ::CreateWindowExW(0, kClass, L"ldb-bypass", WS_POPUP | WS_VISIBLE, 60, 60, 780, 560,
                              nullptr, nullptr, wc.hInstance, nullptr);
    if (!g_win) {
        logx::Fmt(L"desk: window failed %lu", ::GetLastError());
        return;
    }
    ::ShowWindow(g_win, SW_SHOW);
    ::SetForegroundWindow(g_win);
    MSG msg{};
    while (!g_stop && ::GetMessageW(&msg, nullptr, 0, 0)) {
        ::TranslateMessage(&msg);
        ::DispatchMessageW(&msg);
    }
    ::DestroyWindow(g_win);
    logx::Line(L"desk: thread exit");
}

}  // namespace

bool InitDesktopMode() {
    if (g_alt) return true;
    g_default = OpenDefault();
    if (!g_default) {
        logx::Fmt(L"desk: OpenDesktop(Default) failed %lu", ::GetLastError());
        return false;
    }
    g_alt = ::CreateDesktopW(L"LDBBYPASS", nullptr, nullptr, 0, 0x01FF, nullptr);
    if (!g_alt) {
        logx::Fmt(L"desk: CreateDesktop failed %lu", ::GetLastError());
        return false;
    }
    return true;
}

bool LeaveDesktop(const LeaveState& st) {
    (void)st;
    if (!InitDesktopMode()) return false;
    BuildEntryList();
    g_stop = false;
    g_thread = ::CreateThread(nullptr, 0, [](void*) -> DWORD { DeskThread(); return 0; }, nullptr, 0, nullptr);
    for (int i = 0; i < 100 && !g_win; ++i) ::Sleep(10);
    if (!::SwitchDesktop(g_alt)) {
        logx::Fmt(L"desk: SwitchDesktop failed %lu", ::GetLastError());
        return false;
    }
    g_away = true;
    journal::DesktopSwitched(true);
    logx::Line(L"desk: away");
    return true;
}

bool ReturnDesktop(const LeaveState& st) {
    if (!g_away) return false;
    bool ok = false;
    for (int i = 0; i < 5 && !ok; ++i) {
        ok = ::SwitchDesktop(g_default) != FALSE;
        if (!ok) ::Sleep(150);
    }
    g_away = false;
    journal::DesktopSwitched(false);
    g_stop = true;
    if (g_thread) {
        if (g_threadId) ::PostThreadMessageW(g_threadId, WM_QUIT, 0, 0);
        ::WaitForSingleObject(g_thread, 1500);
        ::CloseHandle(g_thread);
        g_thread = nullptr;
        g_threadId = 0;
        g_win = nullptr;
    }
    if (HWND want = PickPending()) {
        u::ActivateWindow(want);
        logx::Fmt(L"desk: activated pending 0x%p", (void*)want);
    } else if (st.ldb) {
        u::ActivateWindow(st.ldb);
    }
    logx::Fmt(L"desk: returned ok=%d", ok);
    return ok;
}

void PumpDesktopWindow() {}

bool DesktopAway() { return g_away; }


// ---------------------------------------------------------------- overlay mode

namespace {

HWND g_hud = nullptr;
constexpr wchar_t kHudClass[] = L"LdbBypassHud";

void FillHud() {
    HWND list = ::GetDlgItem(g_hud, 1);
    if (!list) return;
    ::SendMessageW(list, LB_RESETCONTENT, 0, 0);
    for (HWND h : switcher::Targets()) {
        const std::wstring t = u::TitleOf(h);
        if (!t.empty()) ::SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)t.c_str());
    }
}

LRESULT CALLBACK HudProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
        case WM_CREATE:
            ::CreateWindowExW(0, L"STATIC", L"overlay - double-click a row, Ctrl+Alt+Backspace returns",
                              WS_CHILD | WS_VISIBLE, 12, 8, 520, 20, h, nullptr, nullptr, nullptr);
            ::CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                              WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY, 12, 34, 520, 300, h,
                              (HMENU)1, nullptr, nullptr);
            return 0;
        case WM_COMMAND:
            if (LOWORD(w) == 1 && HIWORD(w) == LBN_DBLCLK) {
                HWND list = (HWND)l;
                const int sel = (int)::SendMessageW(list, LB_GETCURSEL, 0, 0);
                if (sel >= 0) {
                    wchar_t t[512]{};
                    ::SendMessageW(list, LB_GETTEXT, sel, (LPARAM)t);
                    for (HWND c : u::TopLevelWindows())
                        if (u::TitleOf(c) == t) {
                            u::ActivateWindow(c);
                            logx::Fmt(L"overlay: activate 0x%p", (void*)c);
                            break;
                        }
                }
            }
            return 0;
        case WM_CLOSE:
            ::ShowWindow(h, SW_HIDE);
            return 0;
    }
    return ::DefWindowProcW(h, m, w, l);
}

bool EnsureHud() {
    if (g_hud && ::IsWindow(g_hud)) return true;
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc{sizeof wc};
        wc.lpfnWndProc = HudProc;
        wc.hInstance = ::GetModuleHandleW(nullptr);
        wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        wc.lpszClassName = kHudClass;
        wc.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
        reg = ::RegisterClassExW(&wc) != 0;
    }
    if (!reg) return false;
    g_hud = ::CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, kHudClass, L"ldb-bypass",
                              WS_POPUP | WS_BORDER, 40, 120, 560, 380, nullptr, nullptr,
                              ::GetModuleHandleW(nullptr), nullptr);
    return g_hud != nullptr;
}

}  // namespace

bool LeaveOverlay(const LeaveState&) {
    if (!EnsureHud()) return false;
    FillHud();
    ::ShowWindow(g_hud, SW_SHOWNOACTIVATE);
    ::SetWindowPos(g_hud, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    logx::Line(L"overlay: shown");
    return true;
}

bool ReturnOverlay(const LeaveState& st) {
    if (g_hud) ::ShowWindow(g_hud, SW_HIDE);
    const bool ok = (st.ldb && ::IsWindow(st.ldb)) ? u::ActivateWindow(st.ldb) : false;
    logx::Fmt(L"overlay: hidden ok=%d", ok);
    return ok;
}

