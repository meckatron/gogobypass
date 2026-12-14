#include "watchdog.h"
#include "appstate.h"
#include "hook.h"
#include "journal.h"
#include "log.h"
#include "nag.h"
#include "switcher.h"
#include "util.h"
#include <atomic>
#include <thread>

namespace {
std::atomic<bool> g_stop{false};
std::atomic<bool> g_run{false};
std::thread g_thread;
HWND g_ldb = nullptr;
HWND g_nag = nullptr;
HANDLE g_quitEvent = nullptr;
void (*g_onLdbGone)() = nullptr;
}  // namespace

namespace watchdog {

bool ShouldRun() { return g_run; }
void SetLdbWindow(HWND h) { g_ldb = h; }
HWND LdbWindow() { return g_ldb; }
void NoteNagSeen(HWND h) { if (h) g_nag = h; }

void Start() {
    if (g_run) return;
    g_quitEvent = ::CreateEventW(nullptr, TRUE, FALSE, nullptr);
    g_run = true;
    g_stop = false;
    g_thread = std::thread([] {
        while (!g_stop) {
            if (g_ldb && !::IsWindow(g_ldb)) {
                logx::Line(L"watchdog: LDB window vanished, standing by");
                g_ldb = nullptr;
                SetArmed(false);
            }
            // hook sanity: if the LL hook died, put it back
            if (!HookInstalled()) logx::Line(L"watchdog: hook missing");
            // whoever installed last is called first: while the browser owns the foreground we must
            // keep re-taking the head of the chain, it re-installs its own hook while arming
            if (HookInstalled() && Armed() &&
                u::EndsWithNoCase(u::ImageOf(u::PidOf(u::ForegroundWindow())), L"LockDownBrowser.exe"))
                Rehook();
            if (Armed()) nag::DismissWarning();
            if (Armed() && app::Away()) nag::EnsureTaskbarShown();
            if (Armed()) switcher::RefreshTargets();
            ::WaitForSingleObject(g_quitEvent, 60);
        }
        g_run = false;
        journal::RestoreAll();
        nag::RestoreNags();
        logx::Line(L"watchdog: exited, state restored");
    });
}

void Stop() {
    g_stop = true;
    if (g_quitEvent) ::SetEvent(g_quitEvent);
    if (g_thread.joinable()) g_thread.join();
}

}  // namespace watchdog
