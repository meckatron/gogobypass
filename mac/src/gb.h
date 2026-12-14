// shared declarations for gogobypass (macOS)
#pragma once
#import <Cocoa/Cocoa.h>

// ---- logging -------------------------------------------------------------
void GBLog(NSString *fmt, ...) NS_FORMAT_FUNCTION(1, 2);
void GBOpenLog(void);
NSString *GBPath(NSString *leaf);   // ~/Library/Application Support/gogobypass/<leaf>

// ---- licence -------------------------------------------------------------
typedef NS_ENUM(int, GBState) {
    GBStateValid = 0,
    GBStateGrace = 1,
    GBStateExpired = 2,
    GBStateStale = 3,
    GBStateInvalid = 4,
};

extern const int kGBGraceDays;      // 3

NSString *GBMachineId(void);        // 16 hex
NSString *GBMachineIdShort(void);   // first 8, for display
int GBBuildDays(void);              // compile date as days since 2024-01-01

GBState GBCheck(NSString *key, int *daysLeft, NSString **why);
BOOL GBValidate(NSString *key, NSString **why);         // valid or grace
BOOL GBUpdatesText(NSString *key, NSString **out);      // "lifetime" / "updates until …"
BOOL GBExpiryText(NSString *key, NSString **out);       // "lifetime" / "expires …"
BOOL GBRemembered(NSString **key);                      // stored key that still parses
void GBStore(NSString *key, BOOL remember);
void GBForget(void);

// ---- app state -----------------------------------------------------------
BOOL GBLicensed(void);
void GBSetLicensed(BOOL on);
void GBRefreshStatus(void);
NSString *GBStatusText(void);

// ---- switcher ------------------------------------------------------------
void GBMruStart(void);
NSArray<NSRunningApplication *> *GBMruSnapshot(void);   // front first, LockDown last
BOOL GBLockDownFrontmost(void);
void GBSwitcherShow(void);
void GBSwitcherHide(void);
void GBSwitcherCycle(BOOL forward);
void GBSwitcherCommit(void);
BOOL GBSwitcherVisible(void);

// ---- gate window ---------------------------------------------------------
void GBGateShow(void);

// ---- tap -----------------------------------------------------------------
BOOL GBTapStart(void);
void GBTapStop(void);
BOOL GBTapRunning(void);

