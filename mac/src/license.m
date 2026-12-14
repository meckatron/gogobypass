#import "gb.h"
#import <Security/Security.h>
#import <CommonCrypto/CommonDigest.h>
#include <ctime>
#include "license_pub.inc"   // namespace lic { inline constexpr unsigned char kPub[64]; }

const int kGBGraceDays = 3;

static const long long kEpochDays = 19723;  // 2024-01-01 in days since 1970-01-01
static const unsigned kLifetime = 0xffffffffu;

// ---- helpers -------------------------------------------------------------

static int B64Val(unichar c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '-') return 62;
    if (c == '_') return 63;
    return -1;
}

static BOOL UnB64(NSString *in, NSMutableData *out) {
    int buf = 0, bits = 0;
    for (NSUInteger i = 0; i < in.length; ++i) {
        int v = B64Val([in characterAtIndex:i]);
        if (v < 0) return NO;
        buf = (buf << 6) | v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            unsigned char b = (unsigned char)((buf >> bits) & 0xff);
            [out appendBytes:&b length:1];
        }
    }
    return YES;
}

static int DaysFromYmd(int y, int m, int d) {
    struct tm tm = {};
    tm.tm_year = y - 1900;
    tm.tm_mon = m - 1;
    tm.tm_mday = d;
    return (int)(timegm(&tm) / 86400) - (int)kEpochDays;
}

static int Today(void) { return (int)(time(NULL) / 86400) - (int)kEpochDays; }

static unsigned ReadU32(const unsigned char *p) {
    return (unsigned)p[0] | (unsigned)p[1] << 8 | (unsigned)p[2] << 16 | (unsigned)p[3] << 24;
}

int GBBuildDays(void) {
#ifdef GB_BUILD_DATE
    const char *s = GB_BUILD_DATE;   // YYYY-MM-DD, from the Makefile
    return DaysFromYmd((s[0] - '0') * 1000 + (s[1] - '0') * 100 + (s[2] - '0') * 10 + (s[3] - '0'),
                       (s[5] - '0') * 10 + (s[6] - '0'), (s[8] - '0') * 10 + (s[9] - '0'));
#else
    // __DATE__ is "Mmm dd yyyy" when built outside the Makefile
    static const char *const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                          "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    const char *s = __DATE__;
    int m = 1;
    for (int i = 0; i < 12; ++i) {
        if (s[0] == kMonths[i][0] && s[1] == kMonths[i][1] && s[2] == kMonths[i][2]) { m = i + 1; break; }
    }
    int d = (s[4] == ' ' ? 0 : (s[4] - '0') * 10) + (s[5] - '0');
    int y = (s[7] - '0') * 1000 + (s[8] - '0') * 100 + (s[9] - '0') * 10 + (s[10] - '0');
    return DaysFromYmd(y, m, d);
#endif
}

// 32+32 raw r,s -> DER SEQUENCE of two INTEGERs, which Security.framework wants
static NSData *RawToDer(NSData *raw) {
    if (raw.length != 64) return nil;
    const unsigned char *p = (const unsigned char *)raw.bytes;
    unsigned char body[70];
    int n = 0;
    for (int i = 0; i < 2; ++i) {
        const unsigned char *v = p + i * 32;
        int len = 32;
        while (len > 1 && v[0] == 0 && (v[1] & 0x80) == 0) { ++v; --len; }
        body[n++] = 0x02;
        if (v[0] & 0x80) {
            body[n++] = (unsigned char)(len + 1);
            body[n++] = 0x00;
        } else {
            body[n++] = (unsigned char)len;
        }
        memcpy(body + n, v, (size_t)len);
        n += len;
    }
    unsigned char hdr[2] = {0x30, (unsigned char)n};
    NSMutableData *out = [NSMutableData dataWithBytes:hdr length:2];
    [out appendBytes:body length:(NSUInteger)n];
    return out;
}

static BOOL VerifySig(NSData *payload, NSData *sig) {
    if (sig.length != 64) return NO;
    unsigned char xy[65];
    xy[0] = 0x04;
    memcpy(xy + 1, lic::kPub, 64);
    NSDictionary *attrs = @{
        (__bridge id)kSecAttrKeyType : (__bridge id)kSecAttrKeyTypeECSECPrimeRandom,
        (__bridge id)kSecAttrKeyClass : (__bridge id)kSecAttrKeyClassPublic,
    };
    CFErrorRef err = NULL;
    SecKeyRef key = SecKeyCreateWithData((__bridge CFDataRef)[NSData dataWithBytes:xy length:65],
                                         (__bridge CFDictionaryRef)attrs, &err);
    if (!key) {
        GBLog(@"licence: key import failed");
        if (err) CFRelease(err);
        return NO;
    }

    NSMutableData *signedBuf = [NSMutableData dataWithBytes:"GGB1" length:4];
    [signedBuf appendData:payload];
    unsigned char digest[CC_SHA256_DIGEST_LENGTH];
    CC_SHA256(signedBuf.bytes, (CC_LONG)signedBuf.length, digest);

    NSData *der = RawToDer(sig);
    BOOL ok = NO;
    if (der) {
        ok = SecKeyVerifySignature(key, kSecKeyAlgorithmECDSASignatureDigestX962SHA256,
                                   (__bridge CFDataRef)[NSData dataWithBytes:digest length:32],
                                   (__bridge CFDataRef)der, &err);
        if (!ok) GBLog(@"licence: verify failed");
        if (err) CFRelease(err);
    }
    CFRelease(key);
    return ok;
}

static NSString *MachineBytesHex(NSData *payload) {
    if (payload.length < 9) return @"";
    NSMutableString *s = [NSMutableString stringWithCapacity:16];
    const unsigned char *p = (const unsigned char *)payload.bytes;
    for (int i = 1; i <= 8; ++i) [s appendFormat:@"%02x", p[i]];
    return s;
}


// ---- public --------------------------------------------------------------

static GBState Bad(NSString **why, NSString *text) {
    if (why) *why = text;
    return GBStateInvalid;
}

GBState GBCheck(NSString *key, int *daysLeft, NSString **why) {
    NSArray<NSString *> *parts = [key componentsSeparatedByString:@"."];
    if (parts.count != 3) return Bad(why, @"not a licence key");
    if (![parts[0] isEqualToString:@"GGB1"]) return Bad(why, @"unknown key version");

    NSMutableData *payload = [NSMutableData data], *sig = [NSMutableData data];
    if (!UnB64(parts[1], payload)) return Bad(why, @"payload not base64");
    if (!UnB64(parts[2], sig)) return Bad(why, @"signature not base64");
    if (payload.length < 18) return Bad(why, @"payload too short");
    if (!VerifySig(payload, sig)) return Bad(why, @"signature does not match");

    if (![GBMachineId() isEqualToString:MachineBytesHex(payload)])
        return Bad(why, @"key belongs to another machine");

    const unsigned char *p = (const unsigned char *)payload.bytes;
    unsigned expiry = ReadU32(p + 9);
    unsigned updates = ReadU32(p + 14);
    if (why) *why = nil;

    if (updates != kLifetime && GBBuildDays() > (int)updates) {
        if (why) *why = @"this build is newer than the licence covers - renew to update";
        if (daysLeft) *daysLeft = 0;
        return GBStateStale;
    }
    if (expiry == kLifetime) {
        if (daysLeft) *daysLeft = -1;   // lifetime
        return GBStateValid;
    }
    long long left = (long long)expiry - Today();
    if (daysLeft) *daysLeft = (int)left;
    if (left >= 0) return GBStateValid;
    if (left >= -kGBGraceDays) {
        if (why) *why = @"licence expired, grace period";
        return GBStateGrace;
    }
    if (why) *why = @"licence expired";
    return GBStateExpired;
}

BOOL GBValidate(NSString *key, NSString **why) {
    GBState s = GBCheck(key, NULL, why);
    return s == GBStateValid || s == GBStateGrace;
}

static BOOL DateText(unsigned days, NSString *label, NSString **out) {
    if (days == kLifetime) { if (out) *out = @"lifetime"; return YES; }
    time_t t = ((time_t)days + kEpochDays) * 86400;
    struct tm tm;
    gmtime_r(&t, &tm);
    if (out) *out = [NSString stringWithFormat:@"%@ %04d-%02d-%02d", label, tm.tm_year + 1900,
                                               tm.tm_mon + 1, tm.tm_mday];
    return YES;
}

static BOOL PayloadOf(NSString *key, NSMutableData *payload) {
    NSArray<NSString *> *parts = [key componentsSeparatedByString:@"."];
    if (parts.count != 3) return NO;
    return UnB64(parts[1], payload);
}

BOOL GBUpdatesText(NSString *key, NSString **out) {
    NSMutableData *payload = [NSMutableData data];
    if (!PayloadOf(key, payload) || payload.length < 18) return NO;
    return DateText(ReadU32((const unsigned char *)payload.bytes + 14), @"updates until", out);
}

BOOL GBExpiryText(NSString *key, NSString **out) {
    NSMutableData *payload = [NSMutableData data];
    if (!PayloadOf(key, payload) || payload.length < 14) return NO;
    return DateText(ReadU32((const unsigned char *)payload.bytes + 9), @"expires", out);
}

BOOL GBRemembered(NSString **key) {
    NSString *stored = [NSString stringWithContentsOfFile:GBPath(@"license.txt")
                                                 encoding:NSUTF8StringEncoding error:nil];
    stored = [stored stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    if (!stored.length) return NO;
    NSString *why = nil;
    if (GBCheck(stored, NULL, &why) == GBStateInvalid) {
        GBLog(@"licence: stored key rejected (%@)", why);
        return NO;
    }
    if (key) *key = stored;
    return YES;
}

void GBStore(NSString *key, BOOL remember) {
    NSString *path = GBPath(@"license.txt");
    NSFileManager *fm = [NSFileManager defaultManager];
    if (!remember) {
        [fm removeItemAtPath:path error:nil];
        return;
    }
    [key writeToFile:path atomically:YES encoding:NSUTF8StringEncoding error:nil];
    [fm setAttributes:@{NSFilePosixPermissions : @0600} ofItemAtPath:path error:nil];
}

void GBForget(void) {
    [[NSFileManager defaultManager] removeItemAtPath:GBPath(@"license.txt") error:nil];
}
