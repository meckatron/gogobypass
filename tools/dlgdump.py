import ctypes as c
from ctypes import wintypes as w

u = c.WinDLL('user32', use_last_error=True)
EnumProc = c.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
u.EnumWindows.argtypes = [EnumProc, w.LPARAM]
u.EnumChildWindows.argtypes = [w.HWND, EnumProc, w.LPARAM]
u.GetClassNameW.argtypes = [w.HWND, w.LPWSTR, c.c_int]
u.GetWindowTextW.argtypes = [w.HWND, w.LPWSTR, c.c_int]
u.IsWindowVisible.argtypes = [w.HWND]

rows = []


def cls(h):
    b = c.create_unicode_buffer(128)
    u.GetClassNameW(h, b, 128)
    return b.value


def txt(h, n=512):
    b = c.create_unicode_buffer(n)
    u.GetWindowTextW(h, b, n)
    return b.value


def kids(h):
    out = []

    def cb2(ch, l):
        t = txt(ch)
        if t:
            out.append((cls(ch), t))
        return True

    u.EnumChildWindows(h, EnumProc(cb2), 0)
    return out


def cb(h, l):
    if cls(h) == '#32770' and u.IsWindowVisible(h):
        rows.append((h, txt(h, 300), kids(h)))
    return True


u.EnumWindows(EnumProc(cb), 0)
if not rows:
    print('no visible dialogs')
for h, t, k in rows:
    print('DLG 0x%x title=%r' % (h, t))
    for name, kid in k:
        print('   ', name, repr(kid))
