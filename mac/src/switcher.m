#import "gb.h"

static const CGFloat kTile = 56, kGap = 10, kPad = 20, kNameH = 18;

@interface GBHudView : NSView
@property(nonatomic, copy) NSArray<NSRunningApplication *> *apps;
@property(nonatomic) NSInteger index;
@end

@implementation GBHudView
- (BOOL)isFlipped { return NO; }

- (void)drawRect:(NSRect)dirty {
    NSRect b = self.bounds;
    NSBezierPath *bg = [NSBezierPath bezierPathWithRoundedRect:b xRadius:14 yRadius:14];
    [[NSColor colorWithCalibratedWhite:0.09 alpha:0.94] setFill];
    [bg fill];
    [[NSColor colorWithCalibratedWhite:1 alpha:0.08] setStroke];
    bg.lineWidth = 1;
    [bg stroke];

    NSDictionary *nameAttrs = @{
        NSFontAttributeName : [NSFont systemFontOfSize:10],
        NSForegroundColorAttributeName : [NSColor colorWithCalibratedWhite:0.85 alpha:1],
    };
    for (NSInteger i = 0; i < (NSInteger)self.apps.count; ++i) {
        NSRunningApplication *a = self.apps[i];
        NSRect tile = NSMakeRect(kPad + i * (kTile + kGap), b.size.height - kPad - kTile, kTile, kTile);
        if (i == self.index) {
            NSBezierPath *sel = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(tile, -5, -5)
                                                               xRadius:10 yRadius:10];
            [[NSColor colorWithCalibratedRed:0.20 green:0.45 blue:0.85 alpha:0.55] setFill];
            [sel fill];
        }
        NSImage *icon = a.icon ?: [NSImage imageNamed:NSImageNameApplicationIcon];
        [icon drawInRect:tile fromRect:NSZeroRect operation:NSCompositingOperationSourceOver
                fraction:1 respectFlipped:YES hints:nil];

        NSString *name = a.localizedName ?: a.bundleIdentifier ?: @"?";
        NSRect lr = NSMakeRect(tile.origin.x - kGap, 6, kTile + 2 * kGap, kNameH);
        NSMutableParagraphStyle *p = [NSMutableParagraphStyle new];
        p.alignment = NSTextAlignmentCenter;
        p.lineBreakMode = NSLineBreakByTruncatingTail;
        [name drawInRect:lr
          withAttributes:@{NSFontAttributeName : nameAttrs[NSFontAttributeName],
                           NSForegroundColorAttributeName : nameAttrs[NSForegroundColorAttributeName],
                           NSParagraphStyleAttributeName : p}];
    }
}
@end

@interface GBHudPanel : NSPanel
@end

@implementation GBHudPanel
- (BOOL)canBecomeKey { return NO; }
- (BOOL)canBecomeMain { return NO; }
@end

static GBHudPanel *g_panel;
static GBHudView *g_view;
static NSArray<NSRunningApplication *> *g_apps;
static NSInteger g_index;

static void Layout(void) {
    CGFloat w = kPad * 2 + g_apps.count * kTile + (g_apps.count - 1) * kGap;
    CGFloat h = kPad * 2 + kTile + kNameH;
    NSRect vis = NSScreen.mainScreen.visibleFrame;
    NSRect f = NSMakeRect(NSMidX(vis) - w / 2, NSMinY(vis) + 110, w, h);
    [g_panel setFrame:f display:YES];
    g_view.frame = NSMakeRect(0, 0, w, h);
}

BOOL GBSwitcherVisible(void) { return g_panel.isVisible; }

void GBSwitcherShow(void) {
    g_apps = GBMruSnapshot();
    if (!g_apps.count) return;
    g_index = 0;

    if (!g_panel) {
        g_panel = [[GBHudPanel alloc] initWithContentRect:NSMakeRect(0, 0, 10, 10)
                                                styleMask:NSWindowStyleMaskBorderless |
                                                          NSWindowStyleMaskNonactivatingPanel
                                                  backing:NSBackingStoreBuffered
                                                    defer:NO];
        g_panel.opaque = NO;
        g_panel.backgroundColor = NSColor.clearColor;
        g_panel.hasShadow = YES;
        g_panel.level = NSScreenSaverWindowLevel;
        g_panel.collectionBehavior = NSWindowCollectionBehaviorCanJoinAllSpaces |
                                     NSWindowCollectionBehaviorFullScreenAuxiliary |
                                     NSWindowCollectionBehaviorIgnoresCycle;
        g_view = [[GBHudView alloc] initWithFrame:NSMakeRect(0, 0, 10, 10)];
        g_panel.contentView = g_view;
    }
    g_view.apps = g_apps;
    g_view.index = g_index;
    Layout();
    [g_panel orderFrontRegardless];
    GBLog(@"switcher: %lu targets", (unsigned long)g_apps.count);
}

void GBSwitcherHide(void) {
    [g_panel orderOut:nil];
    g_apps = nil;
}

void GBSwitcherCycle(BOOL forward) {
    if (!g_panel.isVisible || !g_apps.count) return;
    g_index = (g_index + (forward ? 1 : -1) + (NSInteger)g_apps.count) % (NSInteger)g_apps.count;
    g_view.index = g_index;
    [g_view setNeedsDisplay:YES];
    GBLog(@"switcher: index %ld [%@]", (long)g_index, g_apps[(NSUInteger)g_index].localizedName);
}

void GBSwitcherCommit(void) {
    if (!g_panel.isVisible) return;
    NSRunningApplication *target = g_apps.count ? g_apps[(NSUInteger)g_index] : nil;
    GBSwitcherHide();
    if (!target) return;
    GBLog(@"activate %@ (%@)", target.localizedName, target.bundleIdentifier);
    [target activateWithOptions:NSApplicationActivateIgnoringOtherApps];
}
