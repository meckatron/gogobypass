#pragma once
#include <string>
#include <string_view>

namespace logx {

void Open(std::wstring_view file);
void Close();
void Line(std::wstring_view text);
void Fmt(const wchar_t* fmt, ...);

struct Scoped {
    explicit Scoped(const wchar_t* what) : what_(what) { Fmt(L"enter %s", what_); }
    ~Scoped() { Fmt(L"leave %s", what_); }
    const wchar_t* what_;
};

}  // namespace logx
