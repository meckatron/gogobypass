#include "shots.h"
#include "log.h"
#include "util.h"
#include <dwmapi.h>
#include <shlobj.h>
#include <wincodec.h>

namespace {

bool MostlyBlack(const void* bits, size_t bytes) {
    const auto* p = static_cast<const BYTE*>(bits);
    for (size_t i = 0; i < bytes; i += 4096) {
        if (p[i]) return false;
    }
    return true;
}

// packed DIB for the clipboard: 32bpp, top-down, full alpha
HGLOBAL PackDib(HBITMAP bmp, int w, int h) {
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    const size_t stride = static_cast<size_t>(w) * 4;
    const size_t total = sizeof(BITMAPINFOHEADER) + stride * static_cast<size_t>(h);
    HGLOBAL mem = ::GlobalAlloc(GMEM_MOVEABLE, total);
    if (!mem) return nullptr;
    auto* dst = static_cast<BYTE*>(::GlobalLock(mem));
    if (!dst) {
        ::GlobalFree(mem);
        return nullptr;
    }
    *reinterpret_cast<BITMAPINFOHEADER*>(dst) = bi.bmiHeader;
    HDC dc = ::GetDC(nullptr);
    ::GetDIBits(dc, bmp, 0, static_cast<UINT>(h), dst + sizeof(BITMAPINFOHEADER), &bi, DIB_RGB_COLORS);
    ::ReleaseDC(nullptr, dc);
    ::GlobalUnlock(mem);
    return mem;
}

bool SavePng(HBITMAP bmp, int w, int h, const std::wstring& path) {
    IWICImagingFactory* fac = nullptr;
    if (FAILED(::CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&fac))))
        return false;
    bool ok = false;
    IWICBitmapEncoder* enc = nullptr;
    IWICStream* stream = nullptr;
    IWICBitmapFrameEncode* frame = nullptr;
    IWICBitmap* src = nullptr;
    if (SUCCEEDED(fac->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) &&
        SUCCEEDED(fac->CreateStream(&stream)) &&
        SUCCEEDED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) &&
        SUCCEEDED(enc->Initialize(stream, WICBitmapEncoderNoCache)) &&
        SUCCEEDED(enc->CreateNewFrame(&frame, nullptr)) &&
        SUCCEEDED(frame->Initialize(nullptr)) &&
        SUCCEEDED(frame->SetSize(static_cast<UINT>(w), static_cast<UINT>(h))) &&
        SUCCEEDED(fac->CreateBitmapFromHBITMAP(bmp, nullptr, WICBitmapIgnoreAlpha, &src)) &&
        SUCCEEDED(frame->WriteSource(src, nullptr))) {
        ok = SUCCEEDED(frame->Commit()) && SUCCEEDED(enc->Commit());
    }
    if (src) src->Release();
    if (frame) frame->Release();
    if (enc) enc->Release();
    if (stream) stream->Release();
    fac->Release();
    return ok;
}

}  // namespace

namespace shots {

bool CaptureWindow(void* hwnd, std::wstring& outPath) {
    HWND h = static_cast<HWND>(hwnd);
    if (!h || !::IsWindow(h)) h = ::GetForegroundWindow();
    if (!h) return false;
    if (HWND root = ::GetAncestor(h, GA_ROOT)) h = root;

    RECT r{};
    if (FAILED(::DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r)))
        ::GetWindowRect(h, &r);
    const int w = r.right - r.left;
    const int hgt = r.bottom - r.top;
    if (w < 8 || hgt < 8) return false;

    HDC screen = ::GetDC(nullptr);
    HDC mem = ::CreateCompatibleDC(screen);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -hgt;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bmp = ::CreateDIBSection(mem, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bmp) {
        ::DeleteDC(mem);
        ::ReleaseDC(nullptr, screen);
        return false;
    }
    HGDIOBJ old = ::SelectObject(mem, bmp);

    // the browser's own rendering first; screen copy only if that came back empty
    bool got = ::PrintWindow(h, mem, 2) != FALSE || ::GetWindowRect(h, &r);
    if (!got || MostlyBlack(bits, static_cast<size_t>(w) * hgt * 4)) {
        ::BitBlt(mem, 0, 0, w, hgt, screen, r.left, r.top, SRCCOPY | CAPTUREBLT);
        logx::Line(L"shot: fell back to screen copy");
    }

    std::wstring dir = u::JoinPath(u::DataDir(), L"shots");
    ::SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
    SYSTEMTIME st{};
    ::GetLocalTime(&st);
    wchar_t name[64]{};
    swprintf_s(name, L"shot-%04u%02u%02u-%02u%02u%02u.png", st.wYear, st.wMonth, st.wDay, st.wHour,
               st.wMinute, st.wSecond);
    outPath = u::JoinPath(dir, name);

    const bool saved = SavePng(bmp, w, hgt, outPath);
    logx::Fmt(L"shot: %dx%d saved=%d path=%s", w, hgt, saved ? 1 : 0, outPath.c_str());

    if (::OpenClipboard(nullptr)) {
        ::EmptyClipboard();
        if (HGLOBAL mem2 = PackDib(bmp, w, hgt)) {
            if (!::SetClipboardData(CF_DIB, mem2)) ::GlobalFree(mem2);
        }
        ::CloseClipboard();
    }

    ::SelectObject(mem, old);
    ::DeleteObject(bmp);
    ::DeleteDC(mem);
    ::ReleaseDC(nullptr, screen);
    return saved;
}

}  // namespace shots
