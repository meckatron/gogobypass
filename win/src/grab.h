#pragma once
#include <windows.h>
#include <string>

namespace grab {

// Copies the selected text out of a window without key events (UI Automation),
// falling back to a synthetic Ctrl+C. Returns the text length copied.
int CopySelection(HWND target);

// Focuses the window and sends Ctrl+V; the caller provides the clipboard content.
bool PasteInto(HWND target);

}  // namespace grab
