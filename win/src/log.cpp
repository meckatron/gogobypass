#include "log.h"
#include "util.h"
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <mutex>

namespace {
std::mutex g_mtx;
HANDLE g_file = INVALID_HANDLE_VALUE;

std::string Stamp() {
    SYSTEMTIME st{};
    ::GetLocalTime(&st);
    char b[64]{};
    std::snprintf(b, sizeof b, "%02u:%02u:%02u.%03u ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    return b;
}

void Raw(std::wstring_view text) {
    std::string line = Stamp() + u::Narrow(text) + "\r\n";
    {
        std::lock_guard lock(g_mtx);
        if (g_file != INVALID_HANDLE_VALUE) {
            DWORD wrote = 0;
            ::WriteFile(g_file, line.data(), (DWORD)line.size(), &wrote, nullptr);
        }
    }
    ::OutputDebugStringW(std::wstring(text).c_str());
}
}  // namespace

namespace logx {

void Open(std::wstring_view file) {
    std::lock_guard lock(g_mtx);
    g_file = ::CreateFileW(std::wstring(file).c_str(), FILE_APPEND_DATA, FILE_SHARE_READ,
                           nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
}

void Close() {
    std::lock_guard lock(g_mtx);
    if (g_file != INVALID_HANDLE_VALUE) {
        ::CloseHandle(g_file);
        g_file = INVALID_HANDLE_VALUE;
    }
}

void Line(std::wstring_view text) { Raw(text); }

void Fmt(const wchar_t* fmt, ...) {
    wchar_t b[1024]{};
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf_s(b, std::size(b), _TRUNCATE, fmt, ap);
    va_end(ap);
    Raw(b);
}

}  // namespace logx
