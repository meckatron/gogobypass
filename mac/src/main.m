#import "gb.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

@interface GBDelegate : NSObject <NSApplicationDelegate>
@end

static NSStatusItem *g_status;
static NSTimer *g_retry;

NSString *GBStatusText(void) {
    NSString *key = nil;
    if (!GBRemembered(&key)) return @"licence: none";
    if (!GBLicensed()) return @"licence: locked";
    int d = 0;
    NSString *why = nil;
    switch (GBCheck(key, &d, &why)) {
        case GBStateGrace: return [NSString stringWithFormat:@"GRACE - renew now (day %d of %d)", -d, kGBGraceDays];
        case GBStateExpired: return @"licence expired";
        case GBStateStale: return @"build newer than licence - renew to update";
        case GBStateInvalid: return @"licence invalid";
        case GBStateValid: break;
    }
    NSString *updates = nil;
    BOOL hasUpdates = GBUpdatesText(key, &updates) && ![updates isEqualToString:@"lifetime"];
    NSString *base = d < 0 ? @"licence: lifetime" : [NSString stringWithFormat:@"licence: %d days left", d];
    return hasUpdates ? [NSString stringWithFormat:@"%@ - %@", base, updates] : base;
}

void GBRefreshStatus(void) {
    if (!g_status) return;
    NSString *key = nil;
    GBState st = GBStateInvalid;
    if (GBRemembered(&key)) st = GBCheck(key, NULL, NULL);
    NSString *glyph = @"gb";
    switch (st) {
        case GBStateValid: glyph = @"gb"; break;
        case GBStateGrace: glyph = @"gb!1"; break;
        case GBStateExpired: glyph = @"gb!x"; break;
        case GBStateStale: glyph = @"gb!u"; break;
        case GBStateInvalid: glyph = GBLicensed() ? @"gb?" : @"gb"; break;
    }
    g_status.button.title = glyph;
    g_status.button.toolTip = GBStatusText();
}

@implementation GBDelegate

- (void)CopyMachineId:(id)sender {
    NSPasteboard *pb = NSPasteboard.generalPasteboard;
    [pb clearContents];
    [pb setString:GBMachineId() forType:NSPasteboardTypeString];
    GBLog(@"machine id copied");
}

- (void)Licence:(id)sender { GBGateShow(); }

- (void)OpenLogs:(id)sender {
    NSString *logs = [GBPath(@"logs") stringByDeletingLastPathComponent];
    [[NSWorkspace sharedWorkspace] openURL:[NSURL fileURLWithPath:logs]];
}

- (void)applicationDidFinishLaunching:(NSNotification *)n {
    GBOpenLog();
    [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];

    GBLog(@"start build=%d machine=%@", GBBuildDays(), GBMachineId());
    if (getenv("GB_DIAG")) {
        printf("machine=%s\nbuild=%d\nstatus=%s\n", GBMachineId().UTF8String, GBBuildDays(),
               GBStatusText().UTF8String);
        fflush(stdout);
        exit(0);
    }

    g_status = [NSStatusBar.systemStatusBar statusItemWithLength:NSVariableStatusItemLength];
    g_status.button.title = @"gb";
    g_status.button.font = [NSFont monospacedSystemFontOfSize:11 weight:NSFontWeightMedium];

    NSMenu *m = [NSMenu new];
    [m addItemWithTitle:@"Licence…" action:@selector(Licence:) keyEquivalent:@""].target = self;
    [m addItemWithTitle:@"Copy machine id" action:@selector(CopyMachineId:) keyEquivalent:@""].target = self;
    [m addItemWithTitle:@"Open logs" action:@selector(OpenLogs:) keyEquivalent:@""].target = self;
    [m addItem:[NSMenuItem separatorItem]];
    [m addItemWithTitle:@"Quit" action:@selector(terminate:) keyEquivalent:@"q"].target = NSApp;
    g_status.menu = m;

    GBMruStart();

    NSString *stored = nil;
    if (GBRemembered(&stored)) {
        GBLog(@"licence: stored key present");
        // a remembered key still has to be submitted once per session, like Windows
    } else {
        GBLog(@"licence: none stored");
    }

    if (!GBTapStart()) {
        g_retry = [NSTimer scheduledTimerWithTimeInterval:5 repeats:YES block:^(NSTimer *t) {
            if (GBTapRunning()) { [t invalidate]; return; }
            if (GBTapStart()) [t invalidate];
        }];
    }
    GBGateShow();
    GBRefreshStatus();

    // die with the exam tool, not before
    signal(SIGTERM, SIG_IGN);
    dispatch_source_t src = dispatch_source_create(DISPATCH_SOURCE_TYPE_SIGNAL, SIGTERM, 0,
                                                    dispatch_get_main_queue());
    dispatch_source_set_event_handler(src, ^{
        GBLog(@"terminated");
        GBTapStop();
        exit(0);
    });
    dispatch_resume(src);

    GBLog(@"running");
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)a { return NO; }

- (void)applicationWillTerminate:(NSNotification *)n { GBTapStop(); }

@end

int main(int argc, const char **argv) {
    @autoreleasepool {
        if (argc > 1 && strcmp(argv[1], "--diag") == 0) setenv("GB_DIAG", "1", 1);
        NSApplication *app = NSApplication.sharedApplication;
        static GBDelegate *delegate;
        delegate = [GBDelegate new];
        app.delegate = delegate;
        [app run];
    }
    return 0;
}
