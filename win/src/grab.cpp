// UIA headers rely on MIDL macros that the lean windows.h stack never defines
#define interface struct
#ifndef MIDL_INTERFACE
#define MIDL_INTERFACE(x) struct __declspec(uuid(x)) __declspec(novtable)
#endif
#ifdef WIN32_LEAN_AND_MEAN
#undef WIN32_LEAN_AND_MEAN
#endif
#include "grab.h"
#include "log.h"
#include "util.h"
#include <rpcndr.h>
#include <UIAutomation.h>
#include <oleauto.h>
#include <cstring>

#pragma comment(lib, "UIAutomationCore.lib")

namespace grab {
namespace {

void ToClipboard(const std::wstring& text) {
    if (text.empty()) return;
    if (!::OpenClipboard(nullptr)) return;
    ::EmptyClipboard();
    const SIZE_T bytes = (text.size() + 1) * sizeof(wchar_t);
    if (HGLOBAL m = ::GlobalAlloc(GMEM_MOVEABLE, bytes)) {
        if (void* p = ::GlobalLock(m)) {
            memcpy(p, text.c_str(), bytes);
            ::GlobalUnlock(m);
            if (!::SetClipboardData(CF_UNICODETEXT, m)) ::GlobalFree(m);
        } else {
            ::GlobalFree(m);
        }
    }
    ::CloseClipboard();
}

void Keys(bool ctrl, WORD vk) {
    INPUT in[4]{};
    in[0].type = INPUT_KEYBOARD;
    in[0].ki.wVk = VK_CONTROL;
    in[1].type = INPUT_KEYBOARD;
    in[1].ki.wVk = vk;
    in[2].type = INPUT_KEYBOARD;
    in[2].ki.wVk = vk;
    in[2].ki.dwFlags = KEYEVENTF_KEYUP;
    in[3].type = INPUT_KEYBOARD;
    in[3].ki.wVk = VK_CONTROL;
    in[3].ki.dwFlags = KEYEVENTF_KEYUP;
    (void)ctrl;
    ::SendInput(4, in, sizeof(INPUT));
}

std::wstring SelectedTextViaUia(HWND target) {
    std::wstring out;
    IUIAutomation* uia = nullptr;
    if (FAILED(::CoCreateInstance(__uuidof(CUIAutomation), nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&uia))))
        return out;
    IUIAutomationElement* focus = nullptr;
    if (SUCCEEDED(uia->GetFocusedElement(&focus)) && focus) {
        const DWORD pid = u::PidOf(target);
        int id = 0;
        if (SUCCEEDED(focus->get_CurrentProcessId(&id)) && static_cast<DWORD>(id) == pid) {
            IUIAutomationTextPattern* tp = nullptr;
            if (SUCCEEDED(focus->GetCurrentPatternAs(UIA_TextPatternId, IID_PPV_ARGS(&tp))) && tp) {
                IUIAutomationTextRangeArray* ranges = nullptr;
                if (SUCCEEDED(tp->GetSelection(&ranges)) && ranges) {
                    int n = 0;
                    ranges->get_Length(&n);
                    for (int i = 0; i < n; ++i) {
                        IUIAutomationTextRange* r = nullptr;
                        if (FAILED(ranges->GetElement(i, &r)) || !r) continue;
                        BSTR b = nullptr;
                        if (SUCCEEDED(r->GetText(-1, &b)) && b) {
                            if (!out.empty()) out.push_back(L'\n');
                            out += b;
                            ::SysFreeString(b);
                        }
                        r->Release();
                    }
                    ranges->Release();
                }
                tp->Release();
            }
        }
        focus->Release();
    }
    uia->Release();
    return out;
}

}  // namespace

int CopySelection(HWND target) {
    if (!target || !::IsWindow(target)) return 0;
    std::wstring text = SelectedTextViaUia(target);
    if (!text.empty()) {
        ToClipboard(text);
        logx::Fmt(L"copy: uia %zu chars", text.size());
        return static_cast<int>(text.size());
    }
    // fallback: let the page copy it itself
    const DWORD before = ::GetClipboardSequenceNumber();
    Keys(true, 'C');
    for (int i = 0; i < 30 && ::GetClipboardSequenceNumber() == before; ++i) ::Sleep(10);
    if (::GetClipboardSequenceNumber() == before) {
        logx::Line(L"copy: nothing selected");
        return 0;
    }
    logx::Line(L"copy: via synthetic ctrl+c");
    return 1;
}

bool PasteInto(HWND target) {
    if (!target || !::IsWindow(target)) return false;
    u::ActivateWindow(target);
    ::Sleep(120);
    Keys(true, 'V');
    logx::Line(L"paste: sent ctrl+v");
    return true;
}

}  // namespace grab
