#include "ds4.h"
#include <IOKit/IOKitLib.h>
#include <IOKit/hid/IOHIDLib.h>
#include <pthread.h>
#include <unistd.h>

static struct ds4_callbacks cbs;
static bool removed, full; // reader thread only

bool ds4_decode(const uint8_t *d, size_t len, struct ds4_state *s) {
    if (len < 45 || d[0] != 0x11) return false;
    s->lx = d[3]; s->ly = d[4]; s->rx = d[5]; s->ry = d[6];
    s->dpad = d[7] & 0x0f;
    s->buttons = (d[7] & 0xf0) | (uint32_t) d[8] << 8 | (uint32_t) (d[9] & 3) << 16;
    s->l2 = d[10]; s->r2 = d[11];
    // Low nibble: level in 10% steps (10-11 = full, above = charging error)
    int level = d[32] & 0x0f;
    s->cable = d[32] & 0x10;
    s->battery = level < 10 ? level * 10 + 5 : s->cable && level > 11 ? -1 : 100;
    for (int f = 0; f < 2; ++f) {
        const uint8_t *t = &d[37 + 4 * f];
        s->touch[f] = (struct ds4_touch) {
            .down = !(t[0] & 0x80),
            .id = t[0] & 0x7f,
            .x = t[1] | (t[2] & 0x0f) << 8,
            .y = t[2] >> 4 | t[3] << 4,
        };
    }
    return true;
}

static void on_report(void *ctx, IOReturn res, void *sender, IOHIDReportType type,
                      uint32_t id, uint8_t *d, CFIndex len) {
    (void) ctx; (void) res; (void) sender; (void) type; (void) id;
    struct ds4_state s;
    if (!ds4_decode(d, len, &s)) return;
    if (!full) {
        full = true;
        cbs.on_status("Connected", true, cbs.userdata);
    }
    cbs.on_state(&s, cbs.userdata);
}

static void on_removed(void *ctx, IOReturn res, void *sender) {
    (void) ctx; (void) res; (void) sender;
    removed = true;
}

static IOHIDDeviceRef find_device(void) {
    int vendor = 0x054c, product[] = {0x09cc, 0x05c4}; // PS4 pad, both revisions
    for (int i = 0; i < 2; ++i) {
        CFMutableDictionaryRef m = IOServiceMatching(kIOHIDDeviceKey);
        CFNumberRef v = CFNumberCreate(NULL, kCFNumberIntType, &vendor);
        CFNumberRef p = CFNumberCreate(NULL, kCFNumberIntType, &product[i]);
        CFDictionarySetValue(m, CFSTR(kIOHIDVendorIDKey), v);
        CFDictionarySetValue(m, CFSTR(kIOHIDProductIDKey), p);
        CFRelease(v);
        CFRelease(p);
        io_service_t svc = IOServiceGetMatchingService(0, m); // consumes m
        if (!svc) continue;
        IOHIDDeviceRef dev = IOHIDDeviceCreate(NULL, svc);
        IOObjectRelease(svc);
        if (dev) return dev;
    }
    return NULL;
}

static void *run(void *arg) {
    (void) arg;
    static uint8_t buf[1024];
    for (;; sleep(1)) {
        IOHIDDeviceRef dev = find_device();
        if (!dev) {
            cbs.on_status("No controller. Press PS to connect it.", false, cbs.userdata);
            continue;
        }
        if (IOHIDDeviceOpen(dev, 0)) {
            cbs.on_status("Could not open the controller", false, cbs.userdata);
            CFRelease(dev);
            continue;
        }
        removed = full = false;
        IOHIDDeviceRegisterInputReportCallback(dev, buf, sizeof(buf), on_report, NULL);
        IOHIDDeviceRegisterRemovalCallback(dev, on_removed, NULL);
        IOHIDDeviceScheduleWithRunLoop(dev, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);

        // Reading the calibration report switches the pad to its full format.
        // Never write to it: output reports froze the connection in testing.
        for (int ticks = 0; !removed; ++ticks) {
            if (!full && ticks % 30 == 0) {
                uint8_t cal[41];
                CFIndex len = sizeof(cal);
                if (IOHIDDeviceGetReport(dev, kIOHIDReportTypeFeature, 0x05, cal, &len))
                    cbs.on_status("Not responding. Hold PS 10s, then press PS.", false,
                                  cbs.userdata);
            }
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.1, false);
        }
        cbs.on_status("Disconnected", false, cbs.userdata);
        IOHIDDeviceUnscheduleFromRunLoop(dev, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
        IOHIDDeviceClose(dev, 0);
        CFRelease(dev);
    }
    return NULL;
}

bool ds4_start(const struct ds4_callbacks *callbacks) {
    cbs = *callbacks;
    pthread_t t;
    return !pthread_create(&t, NULL, run, NULL) && !pthread_detach(t);
}
