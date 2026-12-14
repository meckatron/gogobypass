#import "gb.h"

// most-recently-used order of regular apps, front first
static NSMutableArray<NSRunningApplication *> *g_order;
static id g_obs;

static BOOL IsLDB(NSRunningApplication *app) {
    NSString *bid = app.bundleIdentifier.lowercaseString ?: @"";
    NSString *name = app.localizedName.lowercaseString ?: @"";
    return [bid containsString:@"respondus"] || [name containsString:@"lockdown"];
}

static BOOL Usable(NSRunningApplication *app) {
    if (!app || app.terminated || app.activationPolicy != NSApplicationActivationPolicyRegular) return NO;
    if (app.processIdentifier == NSProcessInfo.processInfo.processIdentifier) return NO;
    return YES;
}

static void Note(NSRunningApplication *app) {
    if (!Usable(app)) return;
    [g_order removeObject:app];
    [g_order insertObject:app atIndex:0];
}

void GBMruStart(void) {
    g_order = [NSMutableArray array];
    for (NSRunningApplication *a in NSWorkspace.sharedWorkspace.runningApplications) {
        if (Usable(a)) [g_order addObject:a];
    }
    g_obs = [NSWorkspace.sharedWorkspace.notificationCenter
        addObserverForName:NSWorkspaceDidActivateApplicationNotification
                    object:nil
                     queue:NSOperationQueue.mainQueue
                usingBlock:^(NSNotification *n) {
                    NSRunningApplication *a = n.userInfo[NSWorkspaceApplicationKey];
                    if (a && !IsLDB(a)) Note(a);
                    GBRefreshStatus();
                }];
}

BOOL GBLockDownFrontmost(void) {
    NSRunningApplication *front = NSWorkspace.sharedWorkspace.frontmostApplication;
    return front && IsLDB(front);
}

NSArray<NSRunningApplication *> *GBMruSnapshot(void) {
    NSMutableArray *out = [NSMutableArray array];
    for (NSRunningApplication *a in g_order) {
        if (Usable(a)) [out addObject:a];
        if (out.count >= 9) break;
    }
    // LockDown itself always last, so "back to the exam" is one step from the end
    NSRunningApplication *ldb = nil;
    for (NSRunningApplication *a in NSWorkspace.sharedWorkspace.runningApplications) {
        if (IsLDB(a) && !a.terminated) { ldb = a; break; }
    }
    if (ldb) {
        [out removeObject:ldb];
        [out addObject:ldb];
    }
    return out;
}
