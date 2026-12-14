#include "appstate.h"
#include "hook.h"
#include "grab.h"
#include "journal.h"
#include "license.h"
#include "log.h"
#include "modes.h"
#include "nag.h"
#include "shots.h"
#include "switcher.h"
#include "ui.h"
#include "util.h"
#include "watchdog.h"
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <algorithm>
#include <atomic>
#include <fstream>
#include <string>
#include <vector>

namespace {

constexpr wchar_t kTrayClass[] = L"LdbBypassTray";
constexpr UINT WM_APP_LEAVE = WM_APP + 1;
constexpr UINT WM_APP_RETURN = WM_APP + 2;
constexpr UINT WM_APP_CYCLE = WM_APP + 3;
constexpr UINT WM_APP_UI = WM_APP + 4;
constexpr UINT WM_APP_START = WM_APP + 5;
constexpr UINT WM_APP_SHOT = WM_APP + 6;
constexpr UINT WM_APP_COPY = WM_APP + 7;
constexpr UINT WM_APP_PASTE = WM_APP + 8;
constexpr UINT kTrayId = 1;
constexpr UINT kMenuExit = 100;
constexpr UINT kMenuDiag = 101;
constexpr UINT kMenuMode = 102;
constexpr UINT kMenuUi = 103;
constexpr UINT kMenuLicence = 104;

HWND g_tray = nullptr;
HINSTANCE g_inst = nullptr;
HWND g_ldb = nullptr;
bool g_away = false;
ModeKind g_mode = ModeKind::Foreground;
HWINEVENTHOOK g_eventHook = nullptr;
DWORD g_oldLockTimeout = 0;
HANDLE g_holdEvent = nullptr;
std::vector<DWORD> g_injected;   // pids already carrying tight.dll
bool g_tight = false;
NOTIFYICONDATAW g_nid{};

void UpdateTooltip() {
    if (!g_tray) return;
    g_nid.hWnd = g_tray;
    g_nid.uID = kTrayId;
    g_nid.uFlags = NIF_TIP;
    wchar_t tip[128]{};
    swprintf_s(tip, L"ldb-bypass: %s, mode %d", g_away ? L"away" : L"armed", (int)g_mode);
    wcscpy_s(g_nid.szTip, tip);
    ::Shell_NotifyIconW(NIM_MODIFY, &g_nid);
}

void SetAway(bool away) {
    g_away = away;
    ::SetAway(away);  // hook-side state: Win opens Start while away
    UpdateTooltip();
}

void DoShot() {
    HWND target = (g_ldb && ::IsWindow(g_ldb)) ? g_ldb : u::ForegroundWindow();
    std::wstring path;
    if (shots::CaptureWindow(target, path)) {
        const size_t cut = path.find_last_of(L"\\/");
        ui::Note(L"shot saved to shots\\" + (cut == std::wstring::npos ? path : path.substr(cut + 1)));
    } else {
        ui::Note(L"shot failed, see the log");
    }
}

void DoCopy() {
    HWND target = (g_ldb && ::IsWindow(g_ldb)) ? g_ldb : u::ForegroundWindow();
    const int n = grab::CopySelection(target);
    ui::Note(n ? L"selection copied to clipboard" : L"nothing selected in the browser");
}

void DoPaste() {
    if (!g_ldb || !::IsWindow(g_ldb)) {
        ui::Note(L"no browser window - paste like normal");
        return;
    }
    grab::PasteInto(g_ldb);
    ui::Note(L"pasted into the browser");
}

void OpenStart() {
    // Win again while Start is open closes it, like the real key
    HWND fg = u::ForegroundWindow();
    if (fg && u::IsShellSurface(fg)) {
        ::keybd_event(VK_ESCAPE, 0, 0, 0);
        ::keybd_event(VK_ESCAPE, 0, KEYEVENTF_KEYUP, 0);
        logx::Line(L"start: shell was open, closed it");
        return;
    }
    // a real mouse click on the Start button; posting to it does nothing on Win11
    if (HWND bar = nag::FindMainTaskbar()) {
        if (HWND start = ::FindWindowExW(bar, nullptr, L"Start", nullptr)) {
            RECT r{};
            ::GetWindowRect(start, &r);
            const POINT p{(r.left + r.right) / 2, (r.top + r.bottom) / 2};
            POINT restore{};
            ::GetCursorPos(&restore);
            ::SetCursorPos(p.x, p.y);
            ::mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0);
            ::Sleep(30);
            ::mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
            logx::Line(L"start: clicked Start button");
            return;
        }
    }
    if (reinterpret_cast<INT_PTR>(::ShellExecuteW(nullptr, L"open", L"explorer.exe", L"shell:AppsFolder",
                                                nullptr, SW_SHOWNORMAL)) > 32) {
        logx::Line(L"start: apps list opened");
        return;
    }
    logx::Line(L"start: both paths failed");
}

LeaveState Snapshot() {
    LeaveState st;
    st.ldb = g_ldb;
    st.previous = u::ForegroundWindow();
    return st;
}

bool InjectInto(DWORD pid) {
    if (!pid) return false;
    if (std::ranges::find(g_injected, pid) != g_injected.end()) return true;
    const std::wstring dll = u::JoinPath(u::ExeDir(), L"tight.dll");
    if (::GetFileAttributesW(dll.c_str()) == INVALID_FILE_ATTRIBUTES) return false;
    HANDLE p = ::OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION |
                                 PROCESS_VM_WRITE,
                             FALSE, pid);
    if (!p) {
        logx::Fmt(L"inject: OpenProcess %lu failed %lu", pid, ::GetLastError());
        return false;
    }
    const SIZE_T bytes = (dll.size() + 1) * sizeof(wchar_t);
    void* mem = ::VirtualAllocEx(p, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    bool ok = false;
    if (mem && ::WriteProcessMemory(p, mem, dll.c_str(), bytes, nullptr)) {
        auto load = reinterpret_cast<LPTHREAD_START_ROUTINE>(
            ::GetProcAddress(::GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW"));
        if (HANDLE th = ::CreateRemoteThread(p, nullptr, 0, load, mem, 0, nullptr)) {
            ::WaitForSingleObject(th, 5000);
            ::CloseHandle(th);
            ok = true;
        }
        ::VirtualFreeEx(p, mem, 0, MEM_RELEASE);
    }
    ::CloseHandle(p);
    if (ok) g_injected.push_back(pid);
    logx::Fmt(L"inject: pid %lu %s", pid, ok ? L"ok" : L"FAILED");
    return ok;
}

void MaybeInject() {
    if (!g_tight || !g_ldb) return;
    InjectInto(u::PidOf(g_ldb));
}

void DismissShell(const wchar_t* why) {
    HWND fg = u::ForegroundWindow();
    if (!fg || !u::IsShellSurface(fg)) return;
    ::keybd_event(VK_ESCAPE, 0, 0, 0);
    ::keybd_event(VK_ESCAPE, 0, KEYEVENTF_KEYUP, 0);
    ::Sleep(140);  // let the shell give focus back before we try to move it
    logx::Fmt(L"shell: closed open Start/tray before %s", why);
}

void DoLeave() {
    if (g_away) return;
    DismissShell(L"leave");
    switcher::ResetCursor();
    switcher::SetCycling(true);
    if (g_holdEvent) ::SetEvent(g_holdEvent);  // browser keeps believing it is foreground
    ::Sleep(40);
    const LeaveState st = Snapshot();
    const bool ok = g_mode == ModeKind::Desktop ? LeaveDesktop(st)
                   : g_mode == ModeKind::Overlay ? LeaveOverlay(st)
                                                 : LeaveForeground(st);
    logx::Fmt(L"leave: mode=%d ok=%d", (int)g_mode, ok ? 1 : 0);
    SetAway(true);
}

void DoReturn() {
    if (!g_away) return;
    DismissShell(L"return");
    const LeaveState st = Snapshot();
    const bool ok = g_mode == ModeKind::Desktop ? ReturnDesktop(st)
                   : g_mode == ModeKind::Overlay ? ReturnOverlay(st)
                                                 : ReturnForeground(st);
    logx::Fmt(L"return: ok=%d ldb=0x%p", ok ? 1 : 0, (void*)st.ldb);
    if (g_holdEvent) ::ResetEvent(g_holdEvent);
    switcher::SetCycling(false);
    SetAway(false);
}

void DoCycle() {
    if (!g_away) {
        DoLeave();
        return;
    }
    DismissShell(L"cycle");
    if (g_mode == ModeKind::Overlay) {
        if (HWND t = switcher::PickTarget(+1)) {
            u::ActivateWindow(t);
            logx::Fmt(L"overlay cycle: 0x%p", (void*)t);
        }
        return;
    }
    if (g_mode == ModeKind::Desktop) {
        ReturnDesktop(Snapshot());
        SetAway(false);
        DoLeave();
        return;
    }
    if (HWND t = switcher::PickTarget(+1)) {
        u::ActivateWindow(t);
        logx::Fmt(L"cycle: 0x%p [%s]", (void*)t, u::TitleOf(t).c_str());
    } else {
        logx::Line(L"cycle: no target");
    }
}

void Diag() {
    logx::Line(L"---- diag ----");
    logx::Fmt(L"elevated=%d mode=%d away=%d hook=%d fg=0x%p class=[%s]", u::IsElevated() ? 1 : 0,
              (int)g_mode, g_away ? 1 : 0, HookInstalled() ? 1 : 0, (void*)u::ForegroundWindow(),
              u::ClassOf(u::ForegroundWindow()).c_str());
    logx::Fmt(L"ldb=0x%p title=[%s]", (void*)g_ldb, g_ldb ? u::TitleOf(g_ldb).c_str() : L"");
    for (HWND bar : nag::FindTaskbars()) logx::Fmt(L"taskbar 0x%p visible=%d", (void*)bar, ::IsWindowVisible(bar));
    for (HWND n : nag::FindNags()) logx::Fmt(L"nag 0x%p visible=%d", (void*)n, ::IsWindowVisible(n));
    journal::DumpTo([](const wchar_t* s) { logx::Line(s); });
    logx::Fmt(L"allowlist entries=%zu any=%d warnings=%d", app::AllowList().size(), app::AnyAllowed() ? 1 : 0,
              nag::WarningCount());
}

void Shutdown();

bool HookSink(KeyAction a) {
    if (!g_tray) return false;
    if (!ui::Licensed()) return false;  // subscription gate: keyboard stays system-default until login
    MaybeInject();  // first chord is the natural moment to arm the in-process layer too
    // no destination and not away: let the system have the key instead of eating it silently
    if (a == KeyAction::CycleForward || a == KeyAction::CycleBackward) {
        if (!g_away && !switcher::HasTarget()) {
            logx::Line(L"chord: no target, passing key through");
            return false;
        }
    }
    const WPARAM wp = a == KeyAction::Leave ? WM_APP_LEAVE
                    : a == KeyAction::Return ? WM_APP_RETURN
                    : a == KeyAction::Start ? WM_APP_START
                    : a == KeyAction::Shot ? WM_APP_SHOT
                    : a == KeyAction::Copy ? WM_APP_COPY
                    : a == KeyAction::Paste ? WM_APP_PASTE
                                            : WM_APP_CYCLE;
    ::PostMessageW(g_tray, (UINT)wp, 0, 0);
    Rehook();  // take the head again immediately after handling, for the next key
    return true;
}

void CALLBACK ForegroundEvent(HWINEVENTHOOK, DWORD, HWND h, LONG, LONG, DWORD, DWORD) {
    if (!h || !g_tray) return;
    if (HWND root = ::GetAncestor(h, GA_ROOT)) h = root;
    const std::wstring cls = u::ClassOf(h);
    if (cls.find(L"LockDownInfoDlg") != std::wstring::npos) watchdog::NoteNagSeen(h);

    const bool ldbImage = u::EndsWithNoCase(u::ImageOf(u::PidOf(h)), L"LockDownBrowser.exe");
    // the process owns many hidden helpers (OLEChannelWnd, CicMarshalWnd, ...): only real windows count
    const bool real = ldbImage && ::IsWindowVisible(h) &&
                      (cls.find(L"LockDown") != std::wstring::npos || cls == L"LOCKDOWNCHROME" ||
                       cls == L"#32770" || !u::TitleOf(h).empty());
    if (real) {
        const bool better = !g_ldb || !::IsWindow(g_ldb) || !::IsWindowVisible(g_ldb) ||
                            cls.find(L"LockDown Browser CW") != std::wstring::npos;
        if (better && h != g_ldb) {
            g_ldb = h;
            watchdog::SetLdbWindow(h);
            logx::Fmt(L"ldb window = 0x%p class=[%s] [%s]", (void*)h, cls.c_str(), u::TitleOf(h).c_str());
        }
        if (!Armed()) SetArmed(true);
        MaybeInject();
        Rehook();
        return;
    }
    if (!ldbImage) switcher::NoteForeground(h);
}

const wchar_t* ModeLabel() {
    switch (g_mode) {
        case ModeKind::Desktop: return L"Mode: alternate desktop";
        case ModeKind::Overlay: return L"Mode: overlay";
        default: return L"Mode: foreground";
    }
}

void CycleMode() {
    g_mode = g_mode == ModeKind::Foreground ? ModeKind::Desktop
           : g_mode == ModeKind::Desktop    ? ModeKind::Overlay
                                            : ModeKind::Foreground;
    logx::Fmt(L"mode -> %d", (int)g_mode);
    UpdateTooltip();
}

void TrayMenu() {
    POINT pt{};
    ::GetCursorPos(&pt);
    HMENU m = ::CreatePopupMenu();
    ::AppendMenuW(m, MF_STRING, 1, g_away ? L"Return" : L"Leave");
    ::AppendMenuW(m, MF_STRING, kMenuMode, ModeLabel());
    ::AppendMenuW(m, MF_STRING, kMenuUi, L"Open window...");
    ::AppendMenuW(m, MF_STRING, kMenuLicence, L"Licence key...");
    ::AppendMenuW(m, MF_STRING, kMenuDiag, L"Write diagnostics to log");
    ::AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    ::AppendMenuW(m, MF_STRING, kMenuExit, L"Exit and restore");
    ::SetForegroundWindow(g_tray);
    const UINT cmd = ::TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, g_tray, nullptr);
    ::DestroyMenu(m);
    switch (cmd) {
        case 1: g_away ? DoReturn() : DoLeave(); break;
        case kMenuMode: CycleMode(); break;
        case kMenuUi: ::PostMessageW(g_tray, WM_APP_UI, 0, 0); break;
        case kMenuLicence: ui::OpenLicence(); break;
        case kMenuDiag: Diag(); break;
        case kMenuExit: Shutdown(); break;
    }
}

LRESULT CALLBACK TrayProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            // lower-integrity callers (the asInvoker twin, scripts) must be able to talk to us
            const UINT msgs[] = {WM_CLOSE, WM_APP_LEAVE, WM_APP_RETURN, WM_APP_CYCLE, WM_APP_UI, WM_APP_SHOT,
                                 WM_APP_COPY, WM_APP_PASTE};
            for (UINT m : msgs) ::ChangeWindowMessageFilterEx(h, m, MSGFLT_ALLOW, nullptr);
            return 0;
        }
        case WM_APP + 100: TrayMenu(); return 0;
        case WM_APP_LEAVE: DoLeave(); return 0;
        case WM_APP_RETURN: DoReturn(); return 0;
        case WM_APP_CYCLE: DoCycle(); return 0;
        case WM_APP_UI: ui::Show(g_inst); return 0;
        case WM_APP_SHOT: DoShot(); return 0;
        case WM_APP_COPY: DoCopy(); return 0;
        case WM_APP_PASTE: DoPaste(); return 0;
        case WM_APP_START:
            if (!g_away) DoLeave();   // Start would open behind the browser otherwise
            OpenStart();
            return 0;
        case WM_DESTROY: ::PostQuitMessage(0); return 0;
    }
    return ::DefWindowProcW(h, msg, wp, lp);
}

void Shutdown() {
    UninstallHook();
    if (g_eventHook) ::UnhookWinEvent(g_eventHook);
    if (g_holdEvent) {
        ::CloseHandle(g_holdEvent);
        g_holdEvent = nullptr;
    }
    if (g_oldLockTimeout)
        ::SystemParametersInfoW(SPI_SETFOREGROUNDLOCKTIMEOUT, 0, (void*)(UINT_PTR)g_oldLockTimeout, SPIF_SENDCHANGE);
    journal::RestoreAll();
    nag::RestoreNags();
    if (g_tray) {
        ::Shell_NotifyIconW(NIM_DELETE, &g_nid);
        ::DestroyWindow(g_tray);
        g_tray = nullptr;
    }
    watchdog::Stop();
    logx::Line(L"shutdown complete");
    logx::Close();
    ::ExitProcess(0);
}

}  // namespace

namespace app {

ModeKind GetMode() { return g_mode; }

void SetMode(ModeKind m) {
    g_mode = m;
    logx::Fmt(L"mode -> %d", (int)m);
    UpdateTooltip();
}

bool LdbPresent() { return g_ldb && ::IsWindow(g_ldb); }
bool Away() { return g_away; }
bool Running() { return true; }
std::wstring ConfigPath() { return u::JoinPath(u::ExeDir(), L"config.ini"); }
std::vector<std::wstring> AllowList() { return switcher::AllowedList(); }
bool AnyAllowed() { return switcher::AnyWindow(); }
void SetAnyAllowed(bool on) { switcher::SetAnyWindow(on); }
bool TightEnabled() { return g_tight; }
void SetTight(bool on) {
    g_tight = on;
    logx::Fmt(L"tight -> %d", on ? 1 : 0);
    if (on) MaybeInject();
}
bool PayloadLoaded() {
    return g_ldb && std::ranges::find(g_injected, u::PidOf(g_ldb)) != g_injected.end();
}
bool InjectNow() { return g_ldb && InjectInto(u::PidOf(g_ldb)); }

bool SaveAllow(const std::vector<std::wstring>& list) {
    std::wofstream f(ConfigPath().c_str(), std::ios::trunc);
    if (!f) return false;
    f << L"; written by the window; the tray menu does not touch this file\n";
    f << L"[general]\nany=" << (switcher::AnyWindow() ? 1 : 0) << L"\ntight=" << (g_tight ? 1 : 0) << L"\n";
    f << L"[allow]\n";
    for (const auto& e : list) f << e << L"\n";
    f.close();
    switcher::LoadConfig(ConfigPath());
    return true;
}

void RequestStop() {
    if (g_tray) ::PostMessageW(g_tray, WM_CLOSE, 0, 0);
}

}  // namespace app

int RunGuard(DWORD pid) {
    const std::wstring dir = u::DataDir();
    SYSTEMTIME st{};
    ::GetLocalTime(&st);
    wchar_t name[64]{};
    swprintf_s(name, L"guard-%04u%02u%02u-%02u%02u%02u.log", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    logx::Open(u::JoinPath(dir, name));
    logx::Fmt(L"guard: watching pid %lu", pid);
    HANDLE h = ::OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (h) {
        ::WaitForSingleObject(h, INFINITE);
        ::CloseHandle(h);
    }
    ::Sleep(250);  // a clean shutdown restores first and empties the state file
    journal::RestoreFromFile(u::JoinPath(dir, L"state.txt"));
    logx::Line(L"guard: done");
    logx::Close();
    return 0;
}

void SpawnGuard() {
    wchar_t exe[MAX_PATH * 2]{};
    ::GetModuleFileNameW(nullptr, exe, (DWORD)std::size(exe));
    wchar_t cmd[MAX_PATH * 2 + 32]{};
    swprintf_s(cmd, L"\"%s\" --guard:%lu", exe, ::GetCurrentProcessId());
    STARTUPINFOW si{sizeof si};
    PROCESS_INFORMATION pi{};
    if (::CreateProcessW(exe, cmd, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        logx::Fmt(L"guard spawned pid %lu", pi.dwProcessId);
        ::CloseHandle(pi.hThread);
        ::CloseHandle(pi.hProcess);
    } else {
        logx::Fmt(L"guard spawn failed %lu", ::GetLastError());
    }
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR cmdLine, int) {
    g_inst = inst;
    const bool diagOnly = cmdLine && wcsstr(cmdLine, L"--diag");
    const bool uninstall = cmdLine && wcsstr(cmdLine, L"--uninstall");
    const bool openUi = cmdLine && wcsstr(cmdLine, L"--ui");
    const bool injectOnly = cmdLine && wcsstr(cmdLine, L"--inject");
    const bool force = cmdLine && wcsstr(cmdLine, L"--force");
    const wchar_t* guardArg = cmdLine ? wcsstr(cmdLine, L"--guard:") : nullptr;
    if (guardArg) return RunGuard((DWORD)wcstoul(guardArg + 8, nullptr, 10));

    if (cmdLine && wcsstr(cmdLine, L"--stop")) {
        HWND hit = nullptr;
        ::EnumWindows(
            [](HWND h, LPARAM p) -> BOOL {
                if (u::ClassOf(h) != kTrayClass) return TRUE;
                *reinterpret_cast<HWND*>(p) = h;
                return FALSE;
            },
            reinterpret_cast<LPARAM>(&hit));
        if (hit) {
            // SendMessage is allowed across integrity levels for marshalled messages, PostMessage is not
            DWORD_PTR r = 0;
            ::SendMessageTimeoutW(hit, WM_CLOSE, 0, 0, SMTO_ABORTIFHUNG, 2000, &r);
            return 0;
        }
        return 1;  // not running
    }

    HANDLE once = ::CreateMutexW(nullptr, TRUE, L"Local\\ldb-bypass");
    if (once && ::GetLastError() == ERROR_ALREADY_EXISTS && !force) {
        if (openUi) {
            HWND hit = nullptr;
            ::EnumWindows(
                [](HWND h, LPARAM p) -> BOOL {
                    if (u::ClassOf(h) != kTrayClass) return TRUE;
                    *reinterpret_cast<HWND*>(p) = h;
                    return FALSE;
                },
                reinterpret_cast<LPARAM>(&hit));
            if (hit) ::PostMessageW(hit, WM_APP_UI, 0, 0);
            return 0;
        }
        if (!diagOnly && !uninstall && !injectOnly) {
            ::MessageBoxW(nullptr, L"ldb-bypass is already running (tray icon).", L"ldb-bypass", MB_ICONINFORMATION);
            return 0;
        }
    }

    const std::wstring dir = u::DataDir();
    SYSTEMTIME st{};
    ::GetLocalTime(&st);
    wchar_t name[64]{};
    swprintf_s(name, L"run-%04u%02u%02u-%02u%02u%02u.log", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    logx::Open(u::JoinPath(dir, name));
    ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);  // WIC, for screenshots
    journal::Reset();
    journal::SetStatePath(u::JoinPath(dir, L"state.txt"));
    logx::Fmt(L"start elevated=%d exe=%s", u::IsElevated() ? 1 : 0, u::ExeDir().c_str());
    logx::Fmt(L"machine=%s", lic::MachineId().c_str());
    { std::wstring k; const bool r = lic::Remembered(k); int d = 0; std::wstring w;
      const int s = r ? static_cast<int>(lic::Check(k, &d, &w)) : -1;
      logx::Fmt(L"licence remembered=%d state=%d days=%d (%s)", r ? 1 : 0, s, d, w.c_str()); }

    if (!u::IsElevated())
        logx::Line(L"WARN not elevated: SendInput/SetForegroundWindow against an elevated browser may be refused");

    if (uninstall) {
        journal::RestoreFromFile(u::JoinPath(dir, L"state.txt"));
        nag::RestoreNags();
        logx::Line(L"--uninstall: state restored");
        logx::Close();
        return 0;
    }

    g_holdEvent = ::CreateEventW(nullptr, TRUE, FALSE, L"Local\\ldb-bypass-hold");
    {
        const std::wstring ini = u::JoinPath(u::ExeDir(), L"config.ini");
        g_tight = ::GetPrivateProfileIntW(L"general", L"tight", 1, ini.c_str()) != 0;
        logx::Fmt(L"tight=%d holdEvent=%d", g_tight ? 1 : 0, g_holdEvent ? 1 : 0);
    }

    if (cmdLine && wcsstr(cmdLine, L"--inject")) {
        DWORD pid = 0;
        for (HWND h : u::TopLevelWindows())
            if (u::EndsWithNoCase(u::ImageOf(u::PidOf(h)), L"LockDownBrowser.exe")) { pid = u::PidOf(h); break; }
        logx::Fmt(L"--inject: pid %lu -> %d", pid, InjectInto(pid) ? 1 : 0);
        logx::Close();
        return 0;
    }

    switcher::LoadConfig(u::JoinPath(u::ExeDir(), L"config.ini"));
    {
        // a zero foreground lock timeout lets a background process actually move focus
        UINT t = 0;
        if (::SystemParametersInfoW(SPI_GETFOREGROUNDLOCKTIMEOUT, 0, &t, 0)) g_oldLockTimeout = t;
        ::SystemParametersInfoW(SPI_SETFOREGROUNDLOCKTIMEOUT, 0, (void*)0, SPIF_SENDCHANGE);
        logx::Fmt(L"foreground lock timeout was %lu", g_oldLockTimeout);
    }
    {
        wchar_t m[8]{};
        if (::GetEnvironmentVariableW(L"LDBBYPASS_MODE", m, 8) > 0) {
            const int v = _wtoi(m);
            if (v >= 0 && v <= 2) g_mode = (ModeKind)v;
        }
        logx::Fmt(L"mode at start = %d", (int)g_mode);
    }

    WNDCLASSEXW wc{sizeof wc};
    wc.lpfnWndProc = TrayProc;
    wc.hInstance = inst;
    wc.lpszClassName = kTrayClass;
    ::RegisterClassExW(&wc);
    g_tray = ::CreateWindowExW(0, kTrayClass, L"ldb-bypass", 0, 0, 0, 0, 0, nullptr, nullptr, inst, nullptr);
    if (!g_tray) {
        logx::Fmt(L"tray window failed %lu", ::GetLastError());
        return 1;
    }

    g_nid.cbSize = sizeof g_nid;
    g_nid.hWnd = g_tray;
    g_nid.uID = kTrayId;
    g_nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    g_nid.uCallbackMessage = WM_APP + 100;
    g_nid.hIcon = ::LoadIconW(nullptr, IDI_APPLICATION);
    wcscpy_s(g_nid.szTip, L"ldb-bypass: armed");
    ::Shell_NotifyIconW(NIM_ADD, &g_nid);

    // locate an already running browser, if any
    for (HWND h : u::TopLevelWindows())
        if (u::EndsWithNoCase(u::ImageOf(u::PidOf(h)), L"LockDownBrowser.exe")) { g_ldb = h; break; }
    watchdog::SetLdbWindow(g_ldb);
    SetArmed(g_ldb != nullptr);
    logx::Fmt(L"ldb at start = 0x%p", (void*)g_ldb);

    if (!InstallHook(HookSink)) {
        logx::Line(L"hook failed, falling back to RegisterHotKey");
        ::RegisterHotKey(g_tray, 1, MOD_CONTROL | MOD_ALT, 'L');
        ::RegisterHotKey(g_tray, 2, MOD_CONTROL | MOD_ALT, VK_BACK);
        ::RegisterHotKey(g_tray, 3, MOD_CONTROL | MOD_ALT, VK_TAB);
    }

    g_eventHook = ::SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_OBJECT_SHOW, nullptr, ForegroundEvent,
                                    0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    watchdog::Start();
    SpawnGuard();
    logx::Line(L"running");
    if (openUi) ui::Show(inst);
    else ui::OpenLicence();  // subscription gate on every launch

    if (diagOnly) {
        Diag();
        logx::Close();
        return 0;
    }

    MSG msg{};
    while (::GetMessageW(&msg, nullptr, 0, 0)) {
        if (msg.message == WM_HOTKEY) {
            if (msg.wParam == 1 && !g_away) DoLeave();
            else if (msg.wParam == 2 && g_away) DoReturn();
            else if (msg.wParam == 3) DoCycle();
            continue;
        }
        ::TranslateMessage(&msg);
        ::DispatchMessageW(&msg);
    }
    Shutdown();
    return 0;
}

