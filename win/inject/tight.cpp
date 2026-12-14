// tight.dll - loaded into LockDownBrowser.exe. Makes the browser believe it never lost focus
// while we switch away: its foreground check is GetForegroundWindow(), which we intercept.
#include <windows.h>
#include <atomic>

namespace {

using GetFgFn = HWND(WINAPI*)();

GetFgFn g_real = nullptr;
std::atomic<bool> g_hold{false};
std::atomic<HWND> g_last{nullptr};
HMODULE g_self = nullptr;
constexpr wchar_t kEvent[] = L"Local\\ldb-bypass-hold";
constexpr wchar_t kLog[] = L"ldb-bypass";

void Log(const wchar_t* text) {
    wchar_t dir[MAX_PATH]{};
    if (!::GetEnvironmentVariableW(L"LOCALAPPDATA", dir, MAX_PATH)) return;
    wcscat_s(dir, L"\\ldb-bypass");
    ::CreateDirectoryW(dir, nullptr);
    wcscat_s(dir, L"\\tight.log");
    HANDLE f = ::CreateFileW(dir, FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS,
                             FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD wrote = 0;
    ::WriteFile(f, text, (DWORD)(wcslen(text) * sizeof(wchar_t)), &wrote, nullptr);
    ::WriteFile(f, L"\r\n", 4, &wrote, nullptr);
    ::CloseHandle(f);
}

HWND WINAPI Hook_GetForegroundWindow() {
    if (g_hold.load(std::memory_order_relaxed)) {
        HWND h = g_last.load(std::memory_order_relaxed);
        if (h && ::IsWindow(h)) return h;
    }
    return g_real ? g_real() : ::GetForegroundWindow();
}

// swap the import entry for this module only; survives version changes, no code patching
bool PatchIat(HMODULE mod, const char* dll, const char* fn, void* repl, void** old) {
    auto* base = reinterpret_cast<unsigned char*>(mod);
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
    auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return false;

    for (auto* imp = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); imp->Name; ++imp) {
        const char* name = reinterpret_cast<const char*>(base + imp->Name);
        if (_stricmp(name, dll) != 0) continue;
        auto* thunk = reinterpret_cast<IMAGE_THUNK_DATA*>(base + imp->FirstThunk);
        auto* orig = imp->OriginalFirstThunk ? reinterpret_cast<IMAGE_THUNK_DATA*>(base + imp->OriginalFirstThunk) : thunk;
        for (size_t i = 0; thunk[i].u1.Function; ++i) {
            if (!orig[i].u1.AddressOfData) continue;
            auto* byName = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + orig[i].u1.AddressOfData);
            if (strcmp(reinterpret_cast<const char*>(byName->Name), fn) != 0) continue;
            DWORD oldProt = 0;
            if (!::VirtualProtect(&thunk[i].u1.Function, sizeof(void*), PAGE_READWRITE, &oldProt)) return false;
            if (old) *old = reinterpret_cast<void*>(thunk[i].u1.Function);
            thunk[i].u1.Function = reinterpret_cast<ULONG_PTR>(repl);
            ::VirtualProtect(&thunk[i].u1.Function, sizeof(void*), oldProt, &oldProt);
            ::FlushInstructionCache(::GetCurrentProcess(), nullptr, 0);
            return true;
        }
    }
    return false;
}

DWORD WINAPI Worker(void*) {
    HMODULE user32 = ::GetModuleHandleW(L"user32.dll");
    if (!user32) Log(L"tight: user32 missing");
    g_real = reinterpret_cast<GetFgFn>(::GetProcAddress(user32, "GetForegroundWindow"));
    if (!g_real || !PatchIat(::GetModuleHandleW(nullptr), "user32.dll", "GetForegroundWindow", Hook_GetForegroundWindow,
                             reinterpret_cast<void**>(&g_real))) {
        Log(L"tight: patch FAILED");
        return 0;
    }
    Log(L"tight: patched GetForegroundWindow");

    HANDLE ev = nullptr;
    for (int i = 0; i < 100 && !ev; ++i) {
        ev = ::OpenEventW(SYNCHRONIZE, FALSE, kEvent);
        if (!ev) ::Sleep(50);  // the controller may not have created it yet
    }
    if (!ev) {
        Log(L"tight: hold event missing, idle");
        return 0;
    }
    for (;;) {
        const DWORD s = ::WaitForSingleObject(ev, 50);
        if (s == WAIT_OBJECT_0) {
            if (!g_hold.load()) {
                g_last = g_real();  // remember the browser window before focus moves
                g_hold = true;
            }
        } else if (s == WAIT_TIMEOUT) {
            g_hold = false;
        } else {
            break;  // abandoned
        }
    }
    return 0;
}

}  // namespace

BOOL WINAPI DllMain(HMODULE self, DWORD reason, void*) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = self;
        ::DisableThreadLibraryCalls(self);
        if (HANDLE t = ::CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr)) ::CloseHandle(t);
    }
    return TRUE;
}

extern "C" __declspec(dllexport) void TightUnused() {}
