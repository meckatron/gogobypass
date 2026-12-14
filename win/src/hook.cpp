#include "hook.h"
#include "journal.h"
#include "log.h"
#include "util.h"
#include <atomic>
#include <thread>

namespace {

constexpr DWORD kDeathline = 25;  // ms; if we blow this, pass the key on
constexpr UINT WM_REHOOK = WM_APP + 10;

HHOOK g_hook = nullptr;
HANDLE g_thread = nullptr;
DWORD g_threadId = 0;
std::atomic<bool> g_stop{false};
bool (*g_sink)(KeyAction) = nullptr;
std::atomic<bool> g_swallowUpTab{false};
std::atomic<bool> g_swallowUpWin{false};
bool g_acceptInjected = false;
bool g_keyLog = false;
std::atomic<bool> g_armed{false};
std::atomic<bool> g_awayUser{false};

// modifier state tracked from the hook stream; GetAsyncKeyState from a background
// thread is unreliable for Alt, so the stream is the source of truth
struct Mods { bool ctrl, alt, shift, win; };
Mods g_mods{};

void TrackMods(WPARAM wp, DWORD vk) {
    const bool down = wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN;
    switch (vk) {
        case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL: g_mods.ctrl = down; break;
        case VK_MENU: case VK_LMENU: case VK_RMENU: g_mods.alt = down; break;
        case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT: g_mods.shift = down; break;
        case VK_LWIN: case VK_RWIN: g_mods.win = down; break;
    }
}

bool Down(int vk) {
    switch (vk) {
        case VK_CONTROL: return g_mods.ctrl;
        case VK_MENU: return g_mods.alt;
        case VK_SHIFT: return g_mods.shift;
        case VK_LWIN: case VK_RWIN: return g_mods.win;
        default: return (::GetAsyncKeyState(vk) & 0x8000) != 0;
    }
}

bool MatchChord(WPARAM vk) {
    const bool alt = Down(VK_MENU);
    const bool ctrl = Down(VK_CONTROL);
    const bool shift = Down(VK_SHIFT);
    if (ctrl && alt && vk == 'L') return true;
    if (ctrl && alt && vk == 'S') return true;
    if (ctrl && alt && vk == 'C') return true;
    if (ctrl && alt && vk == 'V') return true;
    if (ctrl && alt && vk == VK_BACK) return true;
    if (ctrl && alt && vk == VK_TAB) return true;
    if (alt && !ctrl && vk == VK_TAB && !shift) return true;
    if (alt && !ctrl && vk == VK_TAB && shift) return true;
    if (!alt && !ctrl && (vk == VK_LWIN || vk == VK_RWIN || vk == VK_TAB && Down(VK_LWIN))) return true;
    if (ctrl && !alt && vk == VK_ESCAPE) return true;
    return false;
}

KeyAction ActionFor(WPARAM vk) {
    if (vk == 'L' && Down(VK_CONTROL) && Down(VK_MENU)) return KeyAction::Leave;
    if (vk == 'S' && Down(VK_CONTROL) && Down(VK_MENU)) return KeyAction::Shot;
    if (vk == 'C' && Down(VK_CONTROL) && Down(VK_MENU)) return KeyAction::Copy;
    if (vk == 'V' && Down(VK_CONTROL) && Down(VK_MENU)) return KeyAction::Paste;
    if (vk == VK_BACK && Down(VK_CONTROL) && Down(VK_MENU)) return KeyAction::Return;
    if (vk == VK_TAB && Down(VK_CONTROL) && Down(VK_MENU)) return KeyAction::CycleForward;
    if (vk == VK_TAB && Down(VK_SHIFT) && Down(VK_MENU)) return KeyAction::CycleBackward;
    // bare Win or Ctrl+Esc is Start, whether we are in the browser or already out
    if (vk == VK_LWIN || vk == VK_RWIN) return KeyAction::Start;
    if (vk == VK_ESCAPE && Down(VK_CONTROL)) return KeyAction::Start;
    if (vk == VK_TAB && Down(VK_MENU)) return KeyAction::CycleForward;
    return KeyAction::CycleForward;
}

LRESULT CALLBACK Proc(int code, WPARAM wparam, LPARAM lparam) {
    if (code < 0) return ::CallNextHookEx(g_hook, code, wparam, lparam);
    const auto* kb = reinterpret_cast<KBDLLHOOKSTRUCT*>(lparam);
    if ((kb->flags & LLKHF_INJECTED) && !g_acceptInjected) {
        TrackMods(wparam, kb->vkCode);
        return ::CallNextHookEx(g_hook, code, wparam, lparam);
    }

    const bool isDown = wparam == WM_KEYDOWN || wparam == WM_SYSKEYDOWN;
    const bool isUp = wparam == WM_KEYUP || wparam == WM_SYSKEYUP;
    TrackMods(wparam, kb->vkCode);
    if (g_keyLog) logx::Fmt(L"key vk=0x%x msg=0x%x flags=0x%x", kb->vkCode, (UINT)wparam, kb->flags);

    if (isUp) {
        if (kb->vkCode == VK_TAB && g_swallowUpTab.exchange(false)) return 1;
        if ((kb->vkCode == VK_LWIN || kb->vkCode == VK_RWIN) && g_swallowUpWin.exchange(false)) return 1;
        return ::CallNextHookEx(g_hook, code, wparam, lparam);
    }
    if (!isDown) return ::CallNextHookEx(g_hook, code, wparam, lparam);

    const DWORD start = ::GetTickCount();
    const bool hit = MatchChord(kb->vkCode);
    if (::GetTickCount() - start > kDeathline) return ::CallNextHookEx(g_hook, code, wparam, lparam);
    if (!hit) return ::CallNextHookEx(g_hook, code, wparam, lparam);

    // outside a browser session, only our own ctrl+alt chords and Start are ours to take
    const KeyAction act = ActionFor(kb->vkCode);
    const bool ownChord = g_mods.ctrl && g_mods.alt;
    if (!ownChord && act != KeyAction::Start && !g_armed) return ::CallNextHookEx(g_hook, code, wparam, lparam);

    if (kb->vkCode == VK_TAB) g_swallowUpTab = true;
    if (kb->vkCode == VK_LWIN || kb->vkCode == VK_RWIN) g_swallowUpWin = true;

    // if the handler has nothing to do, hand the key back so the system can act on it
    if (g_sink && !g_sink(act)) {
        g_swallowUpTab = false;
        g_swallowUpWin = false;
        return ::CallNextHookEx(g_hook, code, wparam, lparam);
    }
    return 1;  // swallowed: the browser never sees it
}

void ThreadMain() {
    g_threadId = ::GetCurrentThreadId();
    ::SetThreadPriority(::GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    g_hook = ::SetWindowsHookExW(WH_KEYBOARD_LL, Proc, ::GetModuleHandleW(nullptr), 0);
    if (!g_hook) {
        logx::Fmt(L"hook: install FAILED %lu", ::GetLastError());
        return;
    }
    logx::Line(L"hook: installed");
    journal::HooksInstalled(true);
    MSG msg{};
    while (!g_stop && ::GetMessageW(&msg, nullptr, 0, 0)) {
        if (msg.message == WM_REHOOK) {
            // whoever installs last is called first; a browser started after us would win
            ::UnhookWindowsHookEx(g_hook);
            g_hook = ::SetWindowsHookExW(WH_KEYBOARD_LL, Proc, ::GetModuleHandleW(nullptr), 0);
            static unsigned n = 0;
            if (!g_hook)
                logx::Fmt(L"hook: rehook FAILED %lu", ::GetLastError());
            else if (++n % 40 == 1)
                logx::Fmt(L"hook: rehook ok (%u)", n);
            continue;
        }
        ::TranslateMessage(&msg);
        ::DispatchMessageW(&msg);
    }
    ::UnhookWindowsHookEx(g_hook);
    g_hook = nullptr;
    journal::HooksInstalled(false);
    logx::Line(L"hook: uninstalled");
}

}  // namespace

bool InstallHook(bool (*sink)(KeyAction)) {
    if (g_thread) return true;
    wchar_t env[8]{};
    g_acceptInjected = ::GetEnvironmentVariableW(L"LDBBYPASS_INJECTED", env, 8) > 0;
    g_keyLog = ::GetEnvironmentVariableW(L"LDBBYPASS_KEYLOG", env, 8) > 0;
    logx::Fmt(L"hook: acceptInjected=%d", g_acceptInjected ? 1 : 0);
    g_sink = sink;
    g_stop = false;
    g_thread = ::CreateThread(nullptr, 0, [](void*) -> DWORD { ThreadMain(); return 0; }, nullptr, 0, nullptr);
    for (int i = 0; i < 100 && !g_hook; ++i) ::Sleep(10);
    return g_hook != nullptr;
}

void UninstallHook() {
    if (!g_thread) return;
    g_stop = true;
    if (g_threadId) ::PostThreadMessageW(g_threadId, WM_QUIT, 0, 0);
    ::WaitForSingleObject(g_thread, 2000);
    ::CloseHandle(g_thread);
    g_thread = nullptr;
    g_threadId = 0;
}

bool HookInstalled() { return g_hook != nullptr; }

void Rehook() {
    if (g_threadId && g_hook) ::PostThreadMessageW(g_threadId, WM_REHOOK, 0, 0);
}

bool Armed() { return g_armed; }

void SetAway(bool on) { g_awayUser = on; }

void SetArmed(bool on) {
    g_armed = on;
    if (!on) {
        g_swallowUpTab = false;
        g_swallowUpWin = false;
    }
    logx::Fmt(L"hook: armed=%d", on ? 1 : 0);
}
