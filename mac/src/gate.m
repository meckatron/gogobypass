#import "gb.h"

static NSWindow *g_win;
static NSTextField *g_key, *g_status;
static NSButton *g_remember;
static BOOL g_licensed;

@interface GBGateTarget : NSObject
- (void)TryLogin:(id)sender;
- (void)Copy:(id)sender;
@end

static GBGateTarget *g_target;

BOOL GBLicensed(void) { return g_licensed; }

void GBSetLicensed(BOOL on) {
    g_licensed = on;
    GBRefreshStatus();
}

@implementation GBGateTarget

- (void)Copy:(id)sender {
    NSPasteboard *pb = NSPasteboard.generalPasteboard;
    [pb clearContents];
    [pb setString:GBMachineId() forType:NSPasteboardTypeString];
    GBLog(@"machine id copied");
}

- (void)TryLogin:(id)sender {
    NSString *key = [g_key.stringValue stringByTrimmingCharactersInSet:
                                     [NSCharacterSet whitespaceAndNewlineCharacterSet]];
    NSString *why = nil;
    int days = 0;
    GBState st = GBCheck(key, &days, &why);

    if (st == GBStateValid || st == GBStateGrace) {
        GBStore(key, g_remember.state == NSControlStateValueOn);
        GBSetLicensed(YES);
        NSString *updates = nil;
        BOOL hasUpdates = GBUpdatesText(key, &updates) && ![updates isEqualToString:@"lifetime"];
        if (st == GBStateGrace) {
            g_status.stringValue = [NSString stringWithFormat:@"accepted, grace day %d of %d - renew",
                                                              -days, kGBGraceDays];
        } else if (days < 0) {
            g_status.stringValue = hasUpdates
                ? [NSString stringWithFormat:@"licence accepted (lifetime) (%@)", updates]
                : @"licence accepted (lifetime)";
        } else {
            g_status.stringValue = hasUpdates
                ? [NSString stringWithFormat:@"licence accepted, %d days left (%@)", days, updates]
                : [NSString stringWithFormat:@"licence accepted, %d days left", days];
        }
        GBLog(@"licence: accepted state=%d days=%d updates=%@", (int)st, days, updates ?: @"-");
        [g_win orderOut:nil];
        GBRefreshStatus();
        return;
    }
    g_status.stringValue = st == GBStateStale ? @"rejected - update your key"
                                              : [NSString stringWithFormat:@"rejected - %@", why];
    GBLog(@"licence: rejected (%@)", why);
}

@end

static NSTextField *Label(NSRect r, CGFloat size, NSColor *c, NSString *text) {
    NSTextField *t = [[NSTextField alloc] initWithFrame:r];
    t.bezeled = NO;
    t.drawsBackground = NO;
    t.editable = NO;
    t.selectable = YES;
    t.font = [NSFont systemFontOfSize:size];
    t.textColor = c;
    t.stringValue = text;
    return t;
}

void GBGateShow(void) {
    if (g_win) {
        [g_win makeKeyAndOrderFront:nil];
        [NSApp activateIgnoringOtherApps:YES];
        return;
    }

    g_win = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 470, 330)
                                        styleMask:NSWindowStyleMaskTitled
                                          backing:NSBackingStoreBuffered
                                            defer:NO];
    g_win.title = @"gogobypass licence";
    g_win.backgroundColor = [NSColor colorWithCalibratedWhite:0.10 alpha:1];
    g_win.releasedWhenClosed = NO;
    NSView *v = g_win.contentView;
    if (!g_target) g_target = [GBGateTarget new];

    NSTextField *title = Label(NSMakeRect(20, 285, 430, 24), 15, NSColor.whiteColor, @"unlock gogobypass");
    title.selectable = NO;
    [v addSubview:title];

    NSTextField *blurb = Label(NSMakeRect(20, 252, 430, 30), 11,
                               [NSColor colorWithCalibratedWhite:0.62 alpha:1],
                               @"Paste your key. Alt+Tab style switching works while LockDown Browser is frontmost.");
    blurb.selectable = NO;
    [v addSubview:blurb];

    NSTextField *mid = Label(NSMakeRect(20, 222, 260, 20), 12,
                             [NSColor colorWithCalibratedWhite:0.80 alpha:1],
                             [NSString stringWithFormat:@"machine %@", GBMachineId()]);
    mid.font = [NSFont monospacedSystemFontOfSize:11 weight:NSFontWeightRegular];
    [v addSubview:mid];

    NSButton *copy = [NSButton buttonWithTitle:@"copy" target:g_target action:@selector(Copy:)];
    copy.frame = NSMakeRect(290, 218, 60, 24);
    copy.bezelStyle = NSBezelStyleRounded;
    [v addSubview:copy];

    g_key = [[NSTextField alloc] initWithFrame:NSMakeRect(20, 180, 430, 26)];
    g_key.placeholderString = @"GGB1.…";
    g_key.font = [NSFont monospacedSystemFontOfSize:11 weight:NSFontWeightRegular];
    NSString *stored = nil;
    if (GBRemembered(&stored)) g_key.stringValue = stored;
    [v addSubview:g_key];

    g_remember = [NSButton checkboxWithTitle:@"Remember" target:nil action:nil];
    g_remember.frame = NSMakeRect(20, 152, 140, 22);
    g_remember.state = NSControlStateValueOn;
    [v addSubview:g_remember];

    NSButton *go = [NSButton buttonWithTitle:@"Activate" target:g_target action:@selector(TryLogin:)];
    go.frame = NSMakeRect(350, 148, 100, 30);
    go.keyEquivalent = @"\r";
    go.bezelStyle = NSBezelStyleRounded;
    [v addSubview:go];

    g_status = Label(NSMakeRect(20, 112, 430, 34), 11, [NSColor colorWithCalibratedWhite:0.75 alpha:1], @"");
    g_status.selectable = NO;
    [v addSubview:g_status];

    NSTextField *foot = Label(NSMakeRect(20, 20, 430, 60), 10,
                              [NSColor colorWithCalibratedWhite:0.45 alpha:1],
                              [NSString stringWithFormat:@"machine id %@  ·  logs in ~/Library/Application Support/gogobypass/logs",
                                                          GBMachineId()]);
    foot.selectable = NO;
    [v addSubview:foot];

    [g_win center];
    [g_win makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];
    [g_win makeFirstResponder:g_key];
}
