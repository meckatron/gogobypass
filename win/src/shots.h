#pragma once
#include <string>

// Grab a window's pixels from inside our own process - no window appears, no
// foreground change, so the browser's focus watchdog sees nothing.
// Writes a PNG into the data dir's shots\ folder and puts it on the clipboard.
namespace shots {
bool CaptureWindow(void* hwnd, std::wstring& outPath);
}
