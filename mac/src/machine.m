#import "gb.h"
#import <IOKit/IOKitLib.h>
#import <DiskArbitration/DiskArbitration.h>
#import <CommonCrypto/CommonDigest.h>

// platform UUID + boot volume UUID, SHA-256, first 8 bytes as hex — stable across
// reboots, changes when the install moves disks (a reissue, same as Windows)
static NSString *PlatformUUID(void) {
    io_service_t svc = IOServiceGetMatchingService(kIOMasterPortDefault,
                                                   IOServiceMatching("IOPlatformExpertDevice"));
    NSString *out = @"";
    if (svc) {
        CFTypeRef v = IORegistryEntryCreateCFProperty(svc, CFSTR(kIOPlatformUUIDKey),
                                                      kCFAllocatorDefault, 0);
        if (v) {
            out = [NSString stringWithString:(__bridge NSString *)v];
            CFRelease(v);
        }
        IOObjectRelease(svc);
    }
    return out;
}

static NSString *VolumeUUID(void) {
    DASessionRef s = DASessionCreate(kCFAllocatorDefault);
    if (!s) return @"";
    DADiskRef d = DADiskCreateFromVolumePath(kCFAllocatorDefault, s, (__bridge CFURLRef)[NSURL fileURLWithPath:@"/"]);
    NSString *out = @"";
    if (d) {
        NSDictionary *desc = CFBridgingRelease(DADiskCopyDescription(d));
        id u = desc[(__bridge NSString *)kDADiskDescriptionVolumeUUIDKey];
        if (u) out = [(NSUUID *)u UUIDString];
        CFRelease(d);
    }
    CFRelease(s);
    return out;
}

NSString *GBMachineId(void) {
    NSString *seed = [NSString stringWithFormat:@"%@:%@", PlatformUUID(), VolumeUUID()];
    unsigned char h[CC_SHA256_DIGEST_LENGTH];
    CC_SHA256(seed.UTF8String, (CC_LONG)seed.length, h);
    NSMutableString *out = [NSMutableString stringWithCapacity:16];
    for (int i = 0; i < 8; ++i) [out appendFormat:@"%02x", h[i]];
    return out;
}

NSString *GBMachineIdShort(void) {
    NSString *id_ = GBMachineId();
    return id_.length >= 8 ? [id_ substringToIndex:8] : id_;
}
