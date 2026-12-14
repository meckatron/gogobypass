#import "gb.h"
#import <sys/time.h>

static FILE *g_log;
static NSString *g_dir;
static NSLock *g_lock;

NSString *GBPath(NSString *leaf) {
    if (!g_dir) {
        NSString *base = [NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory,
                                                               NSUserDomainMask, YES) firstObject];
        g_dir = [base stringByAppendingPathComponent:@"gogobypass"];
        [[NSFileManager defaultManager] createDirectoryAtPath:[g_dir stringByAppendingPathComponent:@"logs"]
                                  withIntermediateDirectories:YES attributes:nil error:nil];
        [[NSFileManager defaultManager] createDirectoryAtPath:[g_dir stringByAppendingPathComponent:@"shots"]
                                  withIntermediateDirectories:YES attributes:nil error:nil];
    }
    return [g_dir stringByAppendingPathComponent:leaf];
}

void GBOpenLog(void) {
    static dispatch_once_t once;
    dispatch_once(&once, ^{ g_lock = [NSLock new]; });
    NSDateFormatter *f = [NSDateFormatter new];
    f.dateFormat = @"yyyyMMdd-HHmmss";
    NSString *name = [NSString stringWithFormat:@"run-%@.log", [f stringFromDate:[NSDate date]]];
    g_log = fopen([GBPath([@"logs" stringByAppendingPathComponent:name]) fileSystemRepresentation], "a");
}

void GBLog(NSString *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    NSString *line = [[NSString alloc] initWithFormat:fmt arguments:ap];
    va_end(ap);

    struct timeval tv;
    gettimeofday(&tv, NULL);
    struct tm tm;
    localtime_r(&tv.tv_sec, &tm);
    char stamp[32];
    snprintf(stamp, sizeof stamp, "%02d:%02d:%02d.%03d", tm.tm_hour, tm.tm_min, tm.tm_sec,
             (int)(tv.tv_usec / 1000));

    NSString *full = [NSString stringWithFormat:@"%s %@", stamp, line];
    fprintf(stderr, "%s\n", full.UTF8String);
    if (!g_log) return;
    [g_lock lock];
    fprintf(g_log, "%s\n", full.UTF8String);
    fflush(g_log);
    [g_lock unlock];
}
