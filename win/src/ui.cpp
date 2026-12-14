#include "ui.h"
#include "appstate.h"
#include "license.h"
#include "log.h"
#include "util.h"
#include <dwmapi.h>
#include <windowsx.h>
#include <shellapi.h>
#include <uxtheme.h>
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
    ID_KEY = 150,
    ID_PASTE,
    ID_REMEMBER,
    ID_LOGIN,
    ID_DISCORD,
    ID_LICBTN = 160,
};

constexpr int kPageLicence = 0, kPageSettings = 1;
int g_page = kPageLicence;
bool g_licensed = false;  // per session: every launch must pass the gate again

std::vector<HWND> g_settingsCtl, g_licenceCtl;

constexpr COLORREF kNight = RGB(0x05, 0x0A, 0x1C), kNight2 = RGB(0x0A, 0x1E, 0x4A),
                   kGlow = RGB(0x2F, 0x8F, 0xE0), kGlowDim = RGB(0x13, 0x3A, 0x66),
                   kIce = RGB(0xC8, 0xE4, 0xFF), kDiscord = RGB(0x58, 0x65, 0xF2);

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

void PaintLicence(HDC dc, const RECT& c) {
    // night gradient
    for (int y = 0; y < c.bottom; ++y) {
        const int t = y * 255 / (c.bottom ? c.bottom : 1);
        const COLORREF col = RGB(GetRValue(kNight) + (GetRValue(kNight2) - GetRValue(kNight)) * t / 255,
                                 GetGValue(kNight) + (GetGValue(kNight2) - GetGValue(kNight)) * t / 255,
                                 GetBValue(kNight) + (GetBValue(kNight2) - GetBValue(kNight)) * t / 255);
        Fill(dc, RECT{0, y, c.right, y + 1}, col);
    }
    const int cx = S(390), cy = S(196);
    for (int i = 0; i < 26; ++i) {
        const int rad = S(150) - i * S(2);
        HPEN p = ::CreatePen(PS_SOLID, 1, kGlowDim);
        auto op = ::SelectObject(dc, p);
        auto ob = ::SelectObject(dc, ::GetStockObject(NULL_BRUSH));
        ::Ellipse(dc, cx - rad, cy - rad, cx + rad, cy + rad);
        ::SelectObject(dc, op);
        ::SelectObject(dc, ob);
        ::DeleteObject(p);
    }
    for (int rad : {S(120), S(93)}) {
        HPEN p = ::CreatePen(PS_SOLID, 2, kGlow);
        auto op = ::SelectObject(dc, p);
        auto ob = ::SelectObject(dc, ::GetStockObject(NULL_BRUSH));
        ::Ellipse(dc, cx - rad, cy - rad, cx + rad, cy + rad);
        ::SelectObject(dc, op);
        ::SelectObject(dc, ob);
        ::DeleteObject(p);
    }
    RECT body{cx - S(19), cy - S(4), cx + S(19), cy + S(44)};
    RoundRect(dc, body, S(6), RGB(0x18, 0x53, 0x8A), kGlow, 2);
    HPEN pen = ::CreatePen(PS_SOLID, 3, kGlow);
    auto op = ::SelectObject(dc, pen);
    auto ob = ::SelectObject(dc, ::GetStockObject(NULL_BRUSH));
    ::Arc(dc, cx - S(16), cy - S(30), cx + S(16), cy + S(6), cx - S(16), cy - S(12), cx + S(16), cy - S(12));
    ::SelectObject(dc, op);
    ::SelectObject(dc, ob);
    ::DeleteObject(pen);
    HBRUSH hole = ::CreateSolidBrush(RGB(0x05, 0x12, 0x26));
    auto oh = ::SelectObject(dc, hole);
    ::Ellipse(dc, cx - S(5), cy + S(14), cx + S(5), cy + S(24));
    ::SelectObject(dc, oh);
    ::DeleteObject(hole);

    Fill(dc, RECT{S(20), S(14), S(58), S(52)}, kNight);
    HBRUSH chip = ::CreateSolidBrush(RGB(0x0D, 0x27, 0x4A));
    auto oc = ::SelectObject(dc, chip);
    ::Ellipse(dc, S(20), S(14), S(58), S(52));
    ::SelectObject(dc, oc);
    ::DeleteObject(chip);
    HPEN silver = ::CreatePen(PS_SOLID, 2, kIce);
    op = ::SelectObject(dc, silver);
    ob = ::SelectObject(dc, ::GetStockObject(NULL_BRUSH));
    ::Rectangle(dc, S(33), S(34), S(45), S(44));
    ::Arc(dc, S(34), S(26), S(44), S(38), S(34), S(30), S(44), S(30));
    ::SelectObject(dc, op);
    ::SelectObject(dc, ob);
    ::DeleteObject(silver);

    ::SetBkMode(dc, TRANSPARENT);
    auto f = ::SelectObject(dc, g_title);
    ::SetTextColor(dc, RGB(255, 255, 255));
    RECT t{S(70), S(14), c.right - S(190), S(50)};
    ::DrawTextW(dc, L"gogobypass+", -1, &t, DT_LEFT | DT_SINGLELINE);
    ::SelectObject(dc, g_small);
    ::SetTextColor(dc, kIce);
    RECT v{c.right - S(180), S(12), c.right - S(16), S(30)};
    ::DrawTextW(dc, L"Version 0.1.0", -1, &v, DT_RIGHT | DT_SINGLELINE);
    ::SetTextColor(dc, RGB(0x8F, 0xC6, 0xF5));
    RECT st{c.right - S(320), S(30), c.right - S(16), S(48)};
    ::DrawTextW(dc, g_note.empty() ? L"enter your licence key" : g_note.c_str(), -1, &st,
                DT_RIGHT | DT_SINGLELINE | DT_END_ELLIPSIS);

    ::SetTextColor(dc, RGB(0x6F, 0x8F, 0xB8));
    RECT m{S(22), S(292), S(420), S(310)};
    ::DrawTextW(dc, (L"machine " + lic::MachineIdShort()).c_str(), -1, &m, DT_LEFT | DT_SINGLELINE);
    ::SelectObject(dc, f);
    Fill(dc, RECT{S(20), S(308), c.right - S(20), S(309)}, kGlowDim);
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

namespace {

std::wstring TrimKey(const wchar_t* in) {
    std::wstring out;
    for (const wchar_t* p = in; *p; ++p)
        if (*p != L' ' && *p != L'\r' && *p != L'\n' && *p != L'\t') out.push_back(*p);
    return out;
}

void SizeClient(int w, int h) {
    RECT r{0, 0, S(w), S(h)};
    ::AdjustWindowRectExForDpi(&r, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE, 0, g_dpi);
    ::SetWindowPos(g_win, nullptr, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER);
}

void ShowPage(int page) {
    g_page = page;
    for (HWND c : g_settingsCtl) if (c) ::ShowWindow(c, page == kPageSettings ? SW_SHOW : SW_HIDE);
    for (HWND c : g_licenceCtl) if (c) ::ShowWindow(c, page == kPageLicence ? SW_SHOW : SW_HIDE);
    SizeClient(page == kPageLicence ? 780 : 620, page == kPageLicence ? 430 : 606);
    if (page == kPageLicence) ::SetFocus(::GetDlgItem(g_win, ID_KEY));
    ::InvalidateRect(g_win, nullptr, TRUE);
}

std::wstring LicenceLine() {
    std::wstring key;
    if (!lic::Remembered(key)) return L"licence: none";
    int d = 0;
    std::wstring why;
    switch (lic::Check(key, &d, &why)) {
        case lic::State::Grace: return L"GRACE - renew now (day " + std::to_wstring(-d) + L" of 3)";
        case lic::State::Expired: return L"licence expired";
        case lic::State::Stale: return L"build newer than licence - renew to update";
        case lic::State::Invalid: return L"licence invalid";
        case lic::State::Valid: break;
    }
    return d < 0 ? L"licence: lifetime" : L"licence: " + std::to_wstring(d) + L" days left";
}

void TryLogin() {
    wchar_t buf[512]{};
    ::GetDlgItemTextW(g_win, ID_KEY, buf, 512);
    const std::wstring key = TrimKey(buf);
    std::wstring why;
    int days = 0;
    const lic::State st = lic::Check(key, &days, &why);
    if (st == lic::State::Valid || st == lic::State::Grace) {
        lic::Store(key, ::IsDlgButtonChecked(g_win, ID_REMEMBER) == BST_CHECKED);
        g_licensed = true;
        std::wstring updates;
        const std::wstring uptxt = lic::UpdatesText(key, updates) ? L" (" + updates + L")" : L"";
        if (st == lic::State::Grace)
            g_note = L"accepted, grace day " + std::to_wstring(-days) + L" of 3 - renew";
        else if (days < 0)
            g_note = L"licence accepted (lifetime)" + uptxt;
        else
            g_note = L"licence accepted, " + std::to_wstring(days) + L" days left" + uptxt;
        logx::Fmt(L"licence: accepted state=%d days=%d updates=%s", (int)st, days, updates.c_str());
        ShowPage(kPageSettings);
        SyncFromState();
        return;
    }
    if (st == lic::State::Stale) g_note = L"rejected - update your key";
    else g_note = L"rejected - " + why;
    ::InvalidateRect(g_win, nullptr, FALSE);
    ::SetFocus(::GetDlgItem(g_win, ID_KEY));
}

}  // namespace

namespace ui {

void Note(const std::wstring& text) {
    g_note = text;
    if (g_win && ::IsWindow(g_win)) ::InvalidateRect(g_win, nullptr, FALSE);
}

bool Visible() { return g_win && ::IsWindowVisible(g_win); }

bool Licensed() { return g_licensed; }

void ShowLicence() {
    if (!g_win) return;
    std::wstring stored;
    if (lic::Remembered(stored)) ::SetDlgItemTextW(g_win, ID_KEY, stored.c_str());
    g_note = L"licence key";
    ShowPage(kPageLicence);
}

void OpenLicence() {
    Show(g_inst);
    ShowLicence();
}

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
        case ID_LICBTN: ShowLicence(); break;
        case ID_LOGIN: TryLogin(); break;
        case ID_PASTE:
            if (::OpenClipboard(g_win)) {
                if (HANDLE h = ::GetClipboardData(CF_UNICODETEXT)) {
                    if (auto* p = static_cast<wchar_t*>(::GlobalLock(h))) {
                        ::SetDlgItemTextW(g_win, ID_KEY, TrimKey(p).c_str());
                        ::GlobalUnlock(h);
                    }
                }
                ::CloseClipboard();
            }
            break;
        case ID_DISCORD:
            ::ShellExecuteW(nullptr, L"open", L"https://discord.com/app", nullptr, nullptr, SW_SHOWNORMAL);
            break;
    }
}

void OnTimer() { if (g_win) SyncFromState(); }

}  // namespace ui


namespace {

RECT g_cardMode, g_cardList, g_cardTight;

void DrawButton(const DRAWITEMSTRUCT* d) {
    const bool primary = d->CtlID == ID_SAVE || d->CtlID == ID_STARTSTOP || d->CtlID == ID_LOGIN;
    const bool hot = reinterpret_cast<HWND>(d->hwndItem) == g_hover;
    const bool down = (d->itemState & ODS_SELECTED) != 0;
    const bool off = (d->itemState & ODS_DISABLED) != 0;
    RECT r = d->rcItem;
    COLORREF fill = primary ? (hot || down ? kAccentHot : kAccent)
                            : (hot || down ? RGB(0xDC, 0xE3, 0xEC) : RGB(0xF1, 0xF3, 0xF7));
    COLORREF edge = primary ? kAccent : kBorder;
    COLORREF textCol = primary ? RGB(255, 255, 255) : kText;
    if (g_page == kPageLicence) {
        if (d->CtlID == ID_DISCORD) {
            fill = hot || down ? RGB(0x47, 0x53, 0xD8) : kDiscord;
            edge = kDiscord;
            textCol = RGB(255, 255, 255);
        } else if (primary) {
            fill = hot || down ? RGB(0x2A, 0x8A, 0xEF) : RGB(0x1B, 0x74, 0xD0);
            edge = kGlow;
            textCol = RGB(255, 255, 255);
        } else {
            fill = hot || down ? RGB(0x14, 0x3C, 0x6E) : RGB(0x0C, 0x24, 0x47);
            edge = kGlowDim;
            textCol = kIce;
        }
        if (d->CtlID == ID_PASTE) ::SelectObject(d->hDC, g_small);
    }
    if (off) fill = RGB(0xF0, 0xF0, 0xF1);
    RoundRect(d->hDC, r, S(6), fill, edge, 1);

    wchar_t text[128]{};
    ::GetWindowTextW(d->hwndItem, text, 128);
    ::SetBkMode(d->hDC, TRANSPARENT);
    ::SetTextColor(d->hDC, off ? kFaint : textCol);
    auto f = ::SelectObject(d->hDC, d->CtlID == ID_PASTE ? g_small : g_font);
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

    {
        ::SetBkMode(dc, TRANSPARENT);
        auto lf = ::SelectObject(dc, g_small);
        ::SetTextColor(dc, kFaint);
        std::wstring line = LicenceLine();
        std::wstring fk, fu;
        if (lic::Remembered(fk) && lic::UpdatesText(fk, fu) && fu != L"lifetime") line += L" - " + fu;
        line += L"  machine " + lic::MachineIdShort();
        RECT lr{S(300), S(556), S(588), S(578)};
        ::DrawTextW(dc, line.c_str(), -1, &lr, DT_RIGHT | DT_SINGLELINE | DT_END_ELLIPSIS);
        ::SelectObject(dc, lf);
    }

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
            Btn(L"Licence", R(214, 566, 80, 30), ID_LICBTN, false);

            // settings page controls, collected so the licence page can hide them
            EnumChildWindows(h, [](HWND c, LPARAM p) -> BOOL {
                RECT r{};
                ::GetWindowRect(c, &r);
                if (r.bottom - r.top < 640) reinterpret_cast<std::vector<HWND>*>(p)->push_back(c);
                return TRUE;
            }, reinterpret_cast<LPARAM>(&g_settingsCtl));

            // licence page
            {
                HFONT mono = MakeFont(11, FW_NORMAL, L"Consolas");
                HWND key = Make(L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, R(20, 316, 700, 34), ID_KEY);
                Font(key, mono);
                g_licenceCtl.push_back(key);
                g_licenceCtl.push_back(Btn(L"paste", R(728, 316, 32, 34), ID_PASTE, false));
                HWND rem = Make(L"BUTTON", L"Remember License", BS_AUTOCHECKBOX, R(272, 398, 180, 22), ID_REMEMBER);
                ::SetWindowTheme(rem, L"", L"");
                g_licenceCtl.push_back(rem);
                g_licenceCtl.push_back(Btn(L"Login", R(640, 390, 120, 38), ID_LOGIN, true));
                g_licenceCtl.push_back(Btn(L"Discord", R(20, 390, 116, 38), ID_DISCORD, false));
                ::SendMessageW(rem, BM_SETCHECK, BST_CHECKED, 0);
            }

            ReloadList();
            SyncFromState();
            {
                std::wstring stored;
                if (lic::Remembered(stored)) ::SetDlgItemTextW(h, ID_KEY, stored.c_str());
                ShowPage(kPageLicence);  // gate every launch, key only prefilled
            }
            ::SetTimer(h, 1, 500, nullptr);
            return 0;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = ::BeginPaint(h, &ps);
            RECT client{};
            ::GetClientRect(h, &client);
            if (g_page == kPageLicence) PaintLicence(dc, client); else PaintBody(h, dc, client);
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
        case WM_CTLCOLORBTN: {
            HDC dc = (HDC)wp;
            static HBRUSH night = ::CreateSolidBrush(RGB(8, 24, 58));
            if (g_page != kPageLicence) return (LRESULT)night;
            ::SetBkColor(dc, RGB(8, 24, 58));
            ::SetTextColor(dc, kIce);
            return (LRESULT)night;
        }
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX: {
            HDC dc = (HDC)wp;
            if (g_page == kPageLicence) {
                static HBRUSH ink = ::CreateSolidBrush(RGB(6, 16, 38));
                ::SetBkColor(dc, RGB(6, 16, 38));
                ::SetTextColor(dc, kIce);
                return (LRESULT)ink;
            }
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
                               id == ID_CLOSE || id == ID_INJECT || id == ID_LOGIN || id == ID_PASTE ||
                               id == ID_DISCORD || id == ID_LICBTN;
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
            mm->ptMinTrackSize = g_page == kPageLicence ? POINT{S(700), S(400)} : POINT{S(620), S(636)};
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
    g_dpi = dpi;
    RECT want{0, 0, 780, 430};
    ::AdjustWindowRectExForDpi(&want, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE, 0, dpi);
    g_win = ::CreateWindowExW(0, kUiClass, L"gogobypass+", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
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

