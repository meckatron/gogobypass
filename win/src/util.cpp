#include "util.h"
#include "log.h"
#include <shlobj.h>
#include <algorithm>

namespace u {

std::wstring ImageOf(DWORD pid) {
    if (!pid) return {};
    HANDLE h = ::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return {};
    wchar_t b[MAX_PATH * 4]{};
    DWORD n = (DWORD)std::size(b);
    std::wstring out;
    if (::QueryFullProcessImageNameW(h, 0, b, &n)) out.assign(b, n);
    ::CloseHandle(h);
    return out;
}

bool IsElevated() {
    HANDLE tok = nullptr;
    if (!::OpenProcessToken(::GetCurrentProcess(), TOKEN_QUERY, &tok)) return false;
    TOKEN_ELEVATION e{};
    DWORD n = 0;
    bool ok = ::GetTokenInformation(tok, TokenElevation, &e, sizeof e, &n) && e.TokenIsElevated;
    ::CloseHandle(tok);
    return ok;
}

std::wstring ExeDir() {
    wchar_t b[MAX_PATH * 2]{};
    ::GetModuleFileNameW(nullptr, b, (DWORD)std::size(b));
    std::wstring p(b);
    auto pos = p.find_last_of(L"\\/");
    return pos == std::wstring::npos ? p : p.substr(0, pos);
}

std::wstring DataDir() {
    wchar_t b[MAX_PATH]{};
    std::wstring dir;
    if (SUCCEEDED(::SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, b))) dir = b;
    dir = JoinPath(dir, L"ldb-bypass");
    ::CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}

std::wstring JoinPath(std::wstring_view a, std::wstring_view b) {
    std::wstring out(a);
    if (!out.empty() && out.back() != L'\\' && out.back() != L'/') out.push_back(L'\\');
    out.append(b);
    return out;
}

bool EndsWithNoCase(std::wstring_view s, std::wstring_view suffix) {
    if (suffix.size() > s.size()) return false;
    auto tail = s.substr(s.size() - suffix.size());
    return std::ranges::equal(tail, suffix, [](wchar_t x, wchar_t y) {
        return ::towlower(x) == ::towlower(y);
    });
}

HWND ForegroundWindow() { return ::GetForegroundWindow(); }

bool IsShellSurface(HWND h) {
    if (!h) return false;
    static const wchar_t* const kClasses[] = {
        L"Windows.UI.Core.CoreWindow", L"XamlExplorerHostIslandWindow", L"MultitaskingViewFrame",
        L"TaskListThumbnailWnd", L"ForegroundStaging", L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd",
        L"Windows.Internal.Shell.TabProxyWindow", L"TopLevelWindowForOverflowXamlIsland",
        L"Progman", L"WorkerW"};
    const std::wstring cls = ClassOf(h);
    for (const wchar_t* k : kClasses)
        if (cls == k) return true;
    return false;
}

bool ActivateWindow(HWND target) {
    if (!target) return false;
    if (HWND root = ::GetAncestor(target, GA_ROOT)) target = root;  // children are not foreground-able
    if (!::IsWindow(target)) return false;
    if (ForegroundWindow() == target) return true;
    if (::IsIconic(target)) ::ShowWindow(target, SW_RESTORE);

    // a kiosk window is often topmost - demote the one we came from and raise the target,
    // otherwise the switch "works" but stays invisible behind the old window
    const HWND prev = ForegroundWindow();
    if (prev && prev != target)
        ::SetWindowPos(prev, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    ::SetWindowPos(target, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);

    const DWORD me = ::GetCurrentThreadId();
    const DWORD fgThread = ::GetWindowThreadProcessId(ForegroundWindow(), nullptr);
    const DWORD tgThread = ::GetWindowThreadProcessId(target, nullptr);
    bool a1 = false, a2 = false;
    if (fgThread && fgThread != me) a1 = ::AttachThreadInput(fgThread, me, TRUE) != FALSE;
    if (tgThread && tgThread != me && tgThread != fgThread) a2 = ::AttachThreadInput(tgThread, me, TRUE) != FALSE;

    bool ok = false;
    for (int i = 0; i < 8 && !ok; ++i) {
        ::SetForegroundWindow(target);
        ::BringWindowToTop(target);
        ::SetActiveWindow(target);
        ok = ForegroundWindow() == target;
        if (!ok) ::Sleep(15);
    }
    if (!ok) {
        logx::Fmt(L"activate: fg=0x%p want=0x%p attach=%d/%d set=%d", (void*)ForegroundWindow(),
                  (void*)target, a1 ? 1 : 0, a2 ? 1 : 0, ::SetForegroundWindow(target));
        ::SwitchToThisWindow(target, TRUE);
        ok = ForegroundWindow() == target;
        logx::Fmt(L"activate: after switch=%d fg=0x%p", ok ? 1 : 0, (void*)ForegroundWindow());
    }
    if (a2) ::AttachThreadInput(tgThread, me, FALSE);
    if (a1) ::AttachThreadInput(fgThread, me, FALSE);
    return ok;
}

std::vector<HWND> TopLevelWindows() {
    std::vector<HWND> out;
    ::EnumWindows([](HWND h, LPARAM p) -> BOOL {
        auto* v = reinterpret_cast<std::vector<HWND>*>(p);
        if (::IsWindowVisible(h) && ::GetWindow(h, GW_OWNER) == nullptr) v->push_back(h);
        return TRUE;
    }, reinterpret_cast<LPARAM>(&out));
    return out;
}

bool IsLockDownClass(std::wstring_view cls) {
    return cls.find(L"LockDown") != std::wstring_view::npos;
}

}  // namespace u
