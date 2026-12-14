#include "ui.h"
#include "appstate.h"
#include "log.h"
#include "util.h"
#include <dwmapi.h>
#include <windowsx.h>
#include <string>
#include <vector>

namespace {

HWND g_win = nullptr;
HINSTANCE g_inst = nullptr;
HFONT g_font = nullptr, g_small = nullptr, g_bold = nullptr, g_title = nullptr, g_sub = nullptr;
UINT g_dpi = 96;
std::wstring g_note;
HWND g_hover = nullptr;
TRACKMOUSEEVENT g_track{sizeof g_track};

enum : int {
    ID_STATUS = 100,
    ID_MODE0 = 110,
    ID_MODE1,
    ID_MODE2,
    ID_LIST = 120,
    ID_EDIT,
    ID_ADD,
    ID_REMOVE,
    ID_ONLY = 125,
    ID_SAVE = 130,
    ID_STARTSTOP,
    ID_CLOSE,
    ID_TIGHT = 136,
    ID_INJECT = 137,
    ID_NOTE = 140,
};

constexpr COLORREF kBg = RGB(0xF4, 0xF5, 0xF7), kCard = RGB(0xFF, 0xFF, 0xFF), kText = RGB(0x11, 0x18, 0x27),
                   kMuted = RGB(0x6B, 0x72, 0x80), kFaint = RGB(0x9A, 0xA1, 0xAF), kAccent = RGB(0x2A, 0x5A, 0xD9),
                   kAccentHot = RGB(0x1E, 0x46, 0xB8), kBorder = RGB(0xDD, 0xE1, 0xE7),
                   kOk = RGB(0x12, 0x9C, 0x6A), kWarn = RGB(0xD9, 0x8A, 0x06), kIdle = RGB(0x9A, 0xA1, 0xAF),
                   kTrack = RGB(0xEE, 0xF1, 0xF5);

int S(int dip) { return ::MulDiv(dip, (int)g_dpi, 96); }
RECT R(int x, int y, int w, int h) { return RECT{S(x), S(y), S(x) + S(w), S(y) + S(h)}; }

HFONT MakeFont(int pt, int weight, const wchar_t* face = L"Segoe UI") {
    return ::CreateFontW(-::MulDiv(pt, (int)g_dpi, 72), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                         OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, VARIABLE_PITCH, face);
}

void Font(HWND c, HFONT f) { if (c) ::SendMessageW(c, WM_SETFONT, (WPARAM)f, TRUE); }

void Fill(HDC dc, RECT r, COLORREF c) {
    HBRUSH b = ::CreateSolidBrush(c);
    ::FillRect(dc, &r, b);
    ::DeleteObject(b);
}

void RoundRect(HDC dc, RECT r, int rad, COLORREF fill, COLORREF edge, int edgeW) {
    // fill first, then outline - an outline-only variant made primary buttons unreadable
    HRGN rgn = ::CreateRoundRectRgn(r.left, r.top, r.right + 1, r.bottom + 1, rad, rad);
    HBRUSH b = ::CreateSolidBrush(fill);
    ::FillRgn(dc, rgn, b);
    ::DeleteObject(b);
    ::DeleteObject(rgn);
    if (edgeW <= 0) return;
    HPEN p = ::CreatePen(PS_SOLID, edgeW, edge);
    auto op = ::SelectObject(dc, p);
    auto ob = ::SelectObject(dc, ::GetStockObject(NULL_BRUSH));
    ::RoundRect(dc, r.left, r.top, r.right, r.bottom, rad, rad);
    ::SelectObject(dc, op);
    ::SelectObject(dc, ob);
    ::DeleteObject(p);
}

HWND Make(const wchar_t* cls, const wchar_t* text, DWORD style, RECT r, int id) {
    HWND c = ::CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, r.left, r.top, r.right - r.left,
                               r.bottom - r.top, g_win, (HMENU)(INT_PTR)id, g_inst, nullptr);
    Font(c, g_font);
    return c;
}

HWND Btn(const wchar_t* text, RECT r, int id, bool primary) {
    return Make(L"BUTTON", text, BS_OWNERDRAW | (primary ? BS_DEFPUSHBUTTON : BS_PUSHBUTTON), r, id);
}


namespace {

RECT Card(HDC dc, RECT outer, const wchar_t* caption, const wchar_t* hint) {
    RoundRect(dc, outer, S(8), kCard, kBorder, 1);
    const int pad = S(14);
    ::SetBkMode(dc, TRANSPARENT);
    auto f = ::SelectObject(dc, g_bold);
    ::SetTextColor(dc, kText);
    RECT cap{outer.left + pad, outer.top + S(9), outer.right - pad, outer.top + S(26)};
    ::DrawTextW(dc, caption, -1, &cap, DT_LEFT | DT_SINGLELINE);
    if (hint) {
        ::SelectObject(dc, g_small);
        ::SetTextColor(dc, kMuted);
        RECT hr{cap.left, cap.bottom - S(2), cap.right, cap.bottom + S(13)};
        ::DrawTextW(dc, hint, -1, &hr, DT_LEFT | DT_SINGLELINE);
    }
    ::SelectObject(dc, f);
    return RECT{outer.left + pad, outer.top + S(hint ? 34 : 26), outer.right - pad, outer.bottom - S(12)};
}

void Note(const std::wstring& text) {
    g_note = text;
    if (g_win && ::IsWindow(g_win)) ::InvalidateRect(g_win, nullptr, FALSE);
}

void ReloadList() {

    HWND list = ::GetDlgItem(g_win, ID_LIST);
    if (!list) return;
    ::SendMessageW(list, LB_RESETCONTENT, 0, 0);
    for (const auto& e : app::AllowList())
        ::SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)e.c_str());
    ::InvalidateRect(list, nullptr, TRUE);
}

std::wstring BuildStamp() {
    wchar_t exe[MAX_PATH]{};
    ::GetModuleFileNameW(nullptr, exe, MAX_PATH);
    WIN32_FILE_ATTRIBUTE_DATA fad{};
    if (!::GetFileAttributesExW(exe, GetFileExInfoStandard, &fad)) return L"";
    FILETIME local{};
    ::FileTimeToLocalFileTime(&fad.ftLastWriteTime, &local);
    SYSTEMTIME st{};
    ::FileTimeToSystemTime(&local, &st);
    wchar_t b[64]{};
    swprintf_s(b, L"build %02u:%02u", st.wHour, st.wMinute);
    return b;
}

void SyncFromState() {
    if (g_note.empty()) {
        g_note = u::IsElevated() ? BuildStamp() : L"not elevated - payload injection unavailable";
    }
    switch (app::GetMode()) {
        case ModeKind::Desktop: ::CheckRadioButton(g_win, ID_MODE0, ID_MODE2, ID_MODE1); break;
        case ModeKind::Overlay: ::CheckRadioButton(g_win, ID_MODE0, ID_MODE2, ID_MODE2); break;
        default: ::CheckRadioButton(g_win, ID_MODE0, ID_MODE2, ID_MODE0); break;
    }
    ::SetDlgItemTextW(g_win, ID_STARTSTOP, app::Running() ? L"Exit and restore" : L"Start");
    ::CheckDlgButton(g_win, ID_ONLY, app::AnyAllowed() ? BST_UNCHECKED : BST_CHECKED);
    ::CheckDlgButton(g_win, ID_TIGHT, app::TightEnabled() ? BST_CHECKED : BST_UNCHECKED);
    if (app::PayloadLoaded())
        ::SetDlgItemTextW(g_win, ID_INJECT, L"Payload loaded");
    else if (!app::LdbPresent())
        ::SetDlgItemTextW(g_win, ID_INJECT, L"No browser open");
    else if (app::TightEnabled())
        ::SetDlgItemTextW(g_win, ID_INJECT, L"Inject payload");
    else
        ::SetDlgItemTextW(g_win, ID_INJECT, L"Inject anyway");
    ::EnableWindow(::GetDlgItem(g_win, ID_INJECT), app::LdbPresent() && !app::PayloadLoaded());
    ::InvalidateRect(g_win, nullptr, FALSE);
}

void PaintHeader(HDC dc, const RECT& client) {
    Fill(dc, RECT{0, 0, client.right, S(76)}, kAccent);
    ::SetBkMode(dc, TRANSPARENT);
    auto t = ::SelectObject(dc, g_title);
    ::SetTextColor(dc, RGB(255, 255, 255));
    RECT tr{S(22), S(13), client.right - S(180), S(41)};
    ::DrawTextW(dc, L"ldb-bypass", -1, &tr, DT_LEFT | DT_SINGLELINE);
    ::SelectObject(dc, g_sub);
    ::SetTextColor(dc, RGB(0xCF, 0xDD, 0xFB));
    RECT sr{S(23), S(43), client.right - S(180), S(61)};
    ::DrawTextW(dc, L"Keyboard and desktop access during a LockDown Browser session", -1, &sr,
                DT_LEFT | DT_SINGLELINE);

    const bool present = app::LdbPresent(), away = app::Away();
    const wchar_t* text = present ? (away ? L"away" : L"armed") : L"no browser";
    SIZE sz{};
    auto f = ::SelectObject(dc, g_font);
    ::GetTextExtentPoint32W(dc, text, (int)wcslen(text), &sz);
    RECT chip{client.right - S(22) - sz.cx - S(34), S(24), client.right - S(22), S(50)};
    RoundRect(dc, chip, S(13), RGB(255, 255, 255), kAccent, 1);
    HBRUSH b = ::CreateSolidBrush(present ? (away ? kWarn : kOk) : kIdle);
    auto ob = ::SelectObject(dc, b);
    ::Ellipse(dc, chip.left + S(10), chip.top + S(10), chip.left + S(21), chip.top + S(21));
    ::SelectObject(dc, ob);
    ::DeleteObject(b);
    ::SetTextColor(dc, kText);
    RECT tr2{chip.left + S(25), chip.top, chip.right, chip.bottom};
    ::DrawTextW(dc, text, -1, &tr2, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    ::SelectObject(dc, f);
}

void PaintEmpty(HDC dc, HWND list) {
    if (!list || ::SendMessageW(list, LB_GETCOUNT, 0, 0) != 0) return;
    RECT r{};
    ::GetWindowRect(list, &r);
    ::MapWindowPoints(nullptr, g_win, (POINT*)&r, 2);
    ::SetBkMode(dc, TRANSPARENT);
    auto f = ::SelectObject(dc, g_small);
    ::SetTextColor(dc, kFaint);
    RECT t{r.left + S(10), r.top + S(8), r.right - S(10), r.bottom};
    ::DrawTextW(dc, L"empty - every window is reachable while \"only these windows\" is off", -1, &t,
                DT_LEFT | DT_WORDBREAK);
    ::SelectObject(dc, f);
}

}  // namespace

}  // namespace

namespace ui {

void Note(const std::wstring& text) {
    g_note = text;
    if (g_win && ::IsWindow(g_win)) ::InvalidateRect(g_win, nullptr, FALSE);
}

bool Visible() { return g_win && ::IsWindowVisible(g_win); }

void Refresh() { if (g_win) SyncFromState(); }

void Close() {
    if (g_win) {
        ::DestroyWindow(g_win);
        g_win = nullptr;
    }
}

void Save() {
    std::vector<std::wstring> list;
    if (HWND lb = ::GetDlgItem(g_win, ID_LIST)) {
        const int n = (int)::SendMessageW(lb, LB_GETCOUNT, 0, 0);
        for (int i = 0; i < n; ++i) {
            wchar_t b[128]{};
            ::SendMessageW(lb, LB_GETTEXT, i, (LPARAM)b);
            if (b[0]) list.emplace_back(b);
        }
    }
    const ModeKind m = ::IsDlgButtonChecked(g_win, ID_MODE1) ? ModeKind::Desktop
                     : ::IsDlgButtonChecked(g_win, ID_MODE2) ? ModeKind::Overlay
                                                             : ModeKind::Foreground;
    app::SetMode(m);
    app::SetAnyAllowed(::IsDlgButtonChecked(g_win, ID_ONLY) != BST_CHECKED);
    app::SetTight(::IsDlgButtonChecked(g_win, ID_TIGHT) == BST_CHECKED);
    const bool ok = app::SaveAllow(list);
    logx::Fmt(L"ui: save mode=%d only=%d tight=%d entries=%zu ok=%d", (int)m,
              app::AnyAllowed() ? 0 : 1, app::TightEnabled() ? 1 : 0, list.size(), ok ? 1 : 0);
    g_note = ok ? L"saved" : L"save failed, see the log";
    SyncFromState();
}

void OnCommand(WPARAM wparam, LPARAM) {
    switch (int id = LOWORD(wparam); id) {
        case ID_MODE0: app::SetMode(ModeKind::Foreground); break;
        case ID_MODE1: app::SetMode(ModeKind::Desktop); break;
        case ID_MODE2: app::SetMode(ModeKind::Overlay); break;
        case ID_ONLY: app::SetAnyAllowed(::IsDlgButtonChecked(g_win, ID_ONLY) != BST_CHECKED); break;
        case ID_TIGHT: app::SetTight(::IsDlgButtonChecked(g_win, ID_TIGHT) == BST_CHECKED); break;
        case ID_ADD: {
            wchar_t b[128]{};
            ::GetDlgItemTextW(g_win, ID_EDIT, b, 128);
            if (b[0]) {
                ::SendDlgItemMessageW(g_win, ID_LIST, LB_ADDSTRING, 0, (LPARAM)b);
                ::SetDlgItemTextW(g_win, ID_EDIT, L"");
                ::InvalidateRect(::GetDlgItem(g_win, ID_LIST), nullptr, TRUE);
            }
            break;
        }
        case ID_REMOVE: {
            const int sel = (int)::SendDlgItemMessageW(g_win, ID_LIST, LB_GETCURSEL, 0, 0);
            if (sel >= 0) {
                ::SendDlgItemMessageW(g_win, ID_LIST, LB_DELETESTRING, (WPARAM)sel, 0);
                ::InvalidateRect(::GetDlgItem(g_win, ID_LIST), nullptr, TRUE);
            }
            break;
        }
        case ID_SAVE: Save(); break;
        case ID_INJECT: g_note = app::InjectNow() ? L"payload injected" : L"injection failed, see the log"; SyncFromState(); break;
        case ID_STARTSTOP:
            if (app::Running()) app::RequestStop(); else Save();
            SyncFromState();
            break;
        case ID_CLOSE: Close(); break;
    }
}

void OnTimer() { if (g_win) SyncFromState(); }

}  // namespace ui


namespace {

RECT g_cardMode, g_cardList, g_cardTight;

void DrawButton(const DRAWITEMSTRUCT* d) {
    const bool primary = d->CtlID == ID_SAVE || d->CtlID == ID_STARTSTOP;
    const bool hot = reinterpret_cast<HWND>(d->hwndItem) == g_hover;
    const bool down = (d->itemState & ODS_SELECTED) != 0;
    const bool off = (d->itemState & ODS_DISABLED) != 0;
    RECT r = d->rcItem;
    COLORREF fill = primary ? (hot || down ? kAccentHot : kAccent)
                            : (hot || down ? RGB(0xDC, 0xE3, 0xEC) : RGB(0xF1, 0xF3, 0xF7));
    if (off) fill = RGB(0xF0, 0xF0, 0xF1);
    RoundRect(d->hDC, r, S(6), fill, primary ? kAccent : kBorder, 1);

    wchar_t text[128]{};
    ::GetWindowTextW(d->hwndItem, text, 128);
    ::SetBkMode(d->hDC, TRANSPARENT);
    ::SetTextColor(d->hDC, off ? kFaint : (primary ? RGB(255, 255, 255) : kText));
    auto f = ::SelectObject(d->hDC, g_font);
    ::DrawTextW(d->hDC, text, -1, &r, DT_CENTER | DT_SINGLELINE | DT_VCENTER);
    if (d->itemState & ODS_FOCUS) {
        RECT fr = r;
        ::InflateRect(&fr, -S(3), -S(3));
        ::DrawFocusRect(d->hDC, &fr);
    }
    ::SelectObject(d->hDC, f);
}

void PaintBody(HWND h, HDC dc, const RECT& client) {
    Fill(dc, client, kBg);
    PaintHeader(dc, client);

    g_cardMode = R(S(16), S(88), 588, 150);
    g_cardList = R(S(16), S(250), 588, 206);

    Card(dc, g_cardMode, L"Mode", L"what leaving the browser should do");
    Card(dc, g_cardList, L"Allowed windows", L"image names, one per line, matched on the name ending");
    Card(dc, R(S(16), S(468), 588, 84), L"In-process layer",
         L"keeps the browser convinced it never lost focus, so it stops warning");

    for (int i = 1; i < 3; ++i) {
        const int y = S(150) + i * S(26);
        Fill(dc, RECT{S(30), y, S(590), y + 1}, kBorder);
    }
    PaintEmpty(dc, ::GetDlgItem(h, ID_LIST));

    ::SetBkMode(dc, TRANSPARENT);
    auto f = ::SelectObject(dc, g_small);
    ::SetTextColor(dc, kFaint);
    RECT note{S(18), S(578), S(300), S(600)};
    ::DrawTextW(dc, g_note.empty() ? L"logs in %LOCALAPPDATA%\\ldb-bypass" : g_note.c_str(), -1, &note,
                DT_LEFT | DT_SINGLELINE);
    ::SelectObject(dc, f);
}

HWND Hint(RECT r, const wchar_t* text) {
    HWND c = Make(L"STATIC", text, SS_LEFT | SS_NOPREFIX, r, -1);
    Font(c, g_small);
    return c;
}

}  // namespace


namespace {

LRESULT CALLBACK Proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            if (!g_win) g_win = h;
            g_dpi = ::GetDpiForWindow(h);
            g_track.dwFlags = TME_LEAVE;
            g_track.hwndTrack = h;
            g_font = MakeFont(10, FW_NORMAL);
            g_small = MakeFont(8, FW_NORMAL);
            g_bold = MakeFont(9, FW_SEMIBOLD);
            g_title = MakeFont(16, FW_SEMIBOLD);
            g_sub = MakeFont(9, FW_NORMAL);

            const wchar_t* labels[3] = {L"foreground", L"alternate desktop", L"overlay HUD"};
            const wchar_t* hints[3] = {L"real switch, browser warns", L"browser sees nothing at all",
                                       L"no focus change, HUD on top"};
            for (int i = 0; i < 3; ++i) {
                const int x = 30 + i * 190;
                Font(Make(L"BUTTON", labels[i], BS_AUTORADIOBUTTON | (i == 0 ? WS_GROUP : 0), R(x, 148, 180, 20),
                          ID_MODE0 + i),
                     g_font);
                Hint(R(x + 18, 168, 166, 28), hints[i]);
            }

            Font(Make(L"BUTTON", L"only these windows", BS_AUTOCHECKBOX, R(30, 300, 200, 20), ID_ONLY), g_font);
            Font(Make(L"LISTBOX", L"", WS_VSCROLL | WS_BORDER | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
                      R(30, 324, 560, 74), ID_LIST),
                 g_font);
            Font(Make(L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, R(30, 404, 380, 24), ID_EDIT), g_font);
            Btn(L"Add", R(416, 404, 56, 24), ID_ADD, false);
            Btn(L"Remove", R(478, 404, 62, 24), ID_REMOVE, false);

            Font(Make(L"BUTTON", L"enabled", BS_AUTOCHECKBOX, R(30, 512, 120, 20), ID_TIGHT), g_font);
            Btn(L"Inject payload", R(452, 506, 138, 26), ID_INJECT, false);

            Btn(L"Save", R(302, 566, 100, 30), ID_SAVE, true);
            Btn(L"Start", R(410, 566, 118, 30), ID_STARTSTOP, true);
            Btn(L"Close", R(536, 566, 52, 30), ID_CLOSE, false);

            ReloadList();
            SyncFromState();
            ::SetTimer(h, 1, 500, nullptr);
            return 0;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = ::BeginPaint(h, &ps);
            RECT client{};
            ::GetClientRect(h, &client);
            PaintBody(h, dc, client);
            ::EndPaint(h, &ps);
            return 0;
        }
        case WM_ERASEBKGND: return 1;
        case WM_DRAWITEM:
            if (reinterpret_cast<DRAWITEMSTRUCT*>(lp)->CtlType == ODT_BUTTON)
                DrawButton(reinterpret_cast<DRAWITEMSTRUCT*>(lp));
            return TRUE;
        case WM_CTLCOLORSTATIC: {
            HDC dc = (HDC)wp;
            ::SetBkColor(dc, kCard);
            ::SetTextColor(dc, kMuted);
            static HBRUSH br = ::CreateSolidBrush(kCard);
            return (LRESULT)br;
        }
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX: {
            HDC dc = (HDC)wp;
            ::SetBkColor(dc, kCard);
            ::SetTextColor(dc, kText);
            static HBRUSH br = ::CreateSolidBrush(kCard);
            return (LRESULT)br;
        }
        case WM_MOUSEMOVE: {
            POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            HWND over = ::ChildWindowFromPoint(h, p);
            const int id = over ? ::GetDlgCtrlID(over) : 0;
            const bool isBtn = id == ID_ADD || id == ID_REMOVE || id == ID_SAVE || id == ID_STARTSTOP ||
                               id == ID_CLOSE || id == ID_INJECT;
            if (!isBtn) over = nullptr;
            if (over != g_hover) {
                HWND was = g_hover;
                g_hover = over;
                if (was) ::InvalidateRect(was, nullptr, FALSE);
                if (over) ::InvalidateRect(over, nullptr, FALSE);
            }
            ::TrackMouseEvent(&g_track);
            return 0;
        }
        case WM_MOUSELEAVE:
            if (g_hover) {
                ::InvalidateRect(g_hover, nullptr, FALSE);
                g_hover = nullptr;
            }
            return 0;
        case WM_GETMINMAXINFO: {
            auto* mm = reinterpret_cast<MINMAXINFO*>(lp);
            mm->ptMinTrackSize = {S(620), S(636)};
            return 0;
        }
        case WM_COMMAND: ui::OnCommand(wp, lp); return 0;
        case WM_TIMER: ui::OnTimer(); return 0;
        case WM_CLOSE:
            ::KillTimer(h, 1);
            ::DestroyWindow(h);
            return 0;
        case WM_DESTROY:
            for (HFONT f : {g_font, g_small, g_bold, g_title, g_sub})
                if (f) ::DeleteObject(f);
            g_font = g_small = g_bold = g_title = g_sub = nullptr;
            g_win = nullptr;
            return 0;
    }
    return ::DefWindowProcW(h, msg, wp, lp);
}

}  // namespace


bool ui::Show(HINSTANCE inst) {
    g_inst = inst;
    if (g_win) {
        ::ShowWindow(g_win, SW_SHOWNORMAL);
        ::SetForegroundWindow(g_win);
        return true;
    }
    WNDCLASSEXW cls{sizeof cls};
    if (!::GetClassInfoExW(inst, kUiClass, &cls)) {
        WNDCLASSEXW r{sizeof r};
        r.lpfnWndProc = Proc;
        r.hInstance = inst;
        r.hbrBackground = nullptr;
        r.lpszClassName = kUiClass;
        r.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
        r.hIcon = ::LoadIconW(nullptr, IDI_APPLICATION);
        ::RegisterClassExW(&r);
    }
    const UINT dpi = g_dpi ? g_dpi : ::GetDpiForSystem();
    RECT want{0, 0, 620, 606};
    ::AdjustWindowRectExForDpi(&want, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE, 0, dpi);
    g_win = ::CreateWindowExW(0, kUiClass, L"ldb-bypass", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                              CW_USEDEFAULT, CW_USEDEFAULT, want.right - want.left, want.bottom - want.top, nullptr,
                              nullptr, inst, nullptr);
    if (!g_win) {
        logx::Fmt(L"ui: create failed %lu", ::GetLastError());
        return false;
    }
    const DWORD corner = 2;
    ::DwmSetWindowAttribute(g_win, 33, &corner, sizeof corner);
    ::ShowWindow(g_win, SW_SHOWNORMAL);
    ::SetForegroundWindow(g_win);
    return true;
}

