#import "gb.h"
#import <ApplicationServices/ApplicationServices.h>

static CFMachPortRef g_tap;
static CFRunLoopSourceRef g_src;
static BOOL g_shiftDown;

static const CGKeyCode kTab = 48, kGrave = 50, kLeft = 123, kRight = 124,
                      kReturn = 36, kKpEnter = 76, kEsc = 53, kCmd = 55;

static CGEventRef Callback(CGEventTapProxy proxy, CGEventType type, CGEventRef ev, void *info) {
    if (type == kCGEventTapDisabledByTimeout || type == kCGEventTapDisabledByUserInput) {
        if (g_tap) CGEventTapEnable(g_tap, true);
        GBLog(@"tap: re-enabled after %d", (int)type);
        return ev;
    }
    if (type != kCGEventKeyDown && type != kCGEventFlagsChanged) return ev;
    if (!GBLicensed()) return ev;

    const CGKeyCode code = (CGKeyCode)CGEventGetIntegerValueField(ev, kCGKeyboardEventKeycode);
    const CGEventFlags f = CGEventGetFlags(ev);
    const BOOL cmd = (f & kCGEventFlagMaskCommand) != 0;
    const BOOL ctrl = (f & kCGEventFlagMaskControl) != 0;
    const BOOL alt = (f & kCGEventFlagMaskAlternate) != 0;
    const BOOL shift = (f & kCGEventFlagMaskShift) != 0;

    // while the panel is up it owns the keyboard
    if (GBSwitcherVisible()) {
        if (type == kCGEventFlagsChanged) {
            if (code == kCmd && !cmd) {
                GBLog(@"switcher: cmd released, committing");
                GBSwitcherCommit();
                return NULL;
            }
            if (code == 56) {  // shift steps back once per press
                if (shift && !g_shiftDown) GBSwitcherCycle(NO);
                g_shiftDown = shift;
                return NULL;
            }
            return ev;
        }
        switch (code) {
            case kTab:
            case kRight: GBSwitcherCycle(!shift); return NULL;
            case kLeft: GBSwitcherCycle(NO); return NULL;
            case kReturn:
            case kKpEnter: GBSwitcherCommit(); return NULL;
            case kEsc: GBSwitcherHide(); return NULL;
            default: return ev;
        }
    }

    if (type != kCGEventKeyDown) return ev;

    const BOOL ldb = GBLockDownFrontmost();
    // Cmd+Tab / Cmd+` : only meaningful while the exam window owns the screen,
    // but Ctrl+Alt+Tab works anywhere so you can get back
    if (code == kTab && cmd) {
        if (!ldb) return ev;
        g_shiftDown = NO;
        GBSwitcherShow();
        return NULL;
    }
    if (code == kTab && ctrl && alt) {
        g_shiftDown = NO;
        GBSwitcherShow();
        return NULL;
    }
    if (code == kGrave && cmd) {
        g_shiftDown = NO;
        GBSwitcherShow();
        GBSwitcherCycle(YES);
        GBSwitcherCommit();
        return NULL;
    }
    return ev;
}

BOOL GBTapStart(void) {
    if (g_tap) return YES;
    NSDictionary *opts = @{ (__bridge id)kAXTrustedCheckOptionPrompt : @YES };
    const BOOL trusted = AXIsProcessTrustedWithOptions((__bridge CFDictionaryRef)opts);

    g_tap = CGEventTapCreate(kCGSessionEventTap, kCGHeadInsertEventTap,
                             kCGEventTapOptionDefault,
                             CGEventMaskBit(kCGEventKeyDown) | CGEventMaskBit(kCGEventFlagsChanged),
                             Callback, NULL);
    if (!g_tap) {
        GBLog(@"tap: create failed (accessibility=%@)", trusted ? @"yes" : @"no");
        return NO;
    }
    g_src = CFMachPortCreateRunLoopSource(kCFAllocatorDefault, g_tap, 0);
    CFRunLoopAddSource(CFRunLoopGetMain(), g_src, kCFRunLoopCommonModes);
    CGEventTapEnable(g_tap, true);
    GBLog(@"tap: installed (accessibility=%@, prompt shown if needed)", trusted ? @"yes" : @"no");
    return YES;
}

void GBTapStop(void) {
    if (g_src) { CFRunLoopRemoveSource(CFRunLoopGetMain(), g_src, kCFRunLoopCommonModes); CFRelease(g_src); g_src = NULL; }
    if (g_tap) { CGEventTapEnable(g_tap, false); CFRelease(g_tap); g_tap = NULL; }
}

BOOL GBTapRunning(void) { return g_tap != NULL; }
