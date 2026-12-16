// Reads the PS4 touchpad over Bluetooth directly from macOS, without SDL.
// Ctrl+C prints a summary. USB is not supported by this test.
#include <IOKit/IOKitLib.h>
#include <IOKit/hid/IOHIDLib.h>
#include <signal.h>
#include <stdio.h>

static volatile sig_atomic_t stop;
static unsigned basic, full, moves, clicks;
static int last_x[2] = {-1, -1}, last_y[2];
static int last_click;

static void on_sigint(int s) { (void) s; stop = 1; }

static void on_report(void *ctx, IOReturn res, void *sender, IOHIDReportType type,
                      uint32_t id, uint8_t *d, CFIndex len) {
    (void) ctx; (void) res; (void) sender; (void) type;
    if (id == 0x01) { ++basic; return; } // basic format: no touch positions
    if (id != 0x11 || len < 45) return;
    if (!full++) printf("Full format active. Slide a finger on the touchpad.\n");

    int click = (d[9] >> 1) & 1;
    if (click != last_click) {
        printf("CLICK %s\n", click ? "down" : "up");
        clicks += click;
        last_click = click;
    }
    for (int f = 0; f < 2; ++f) {
        const uint8_t *t = &d[37 + 4 * f];
        if (t[0] & 0x80) { // finger not touching
            if (last_x[f] >= 0) printf("finger %d up\n", f);
            last_x[f] = -1;
            continue;
        }
        int x = t[1] | (t[2] & 0x0f) << 8;
        int y = t[2] >> 4 | t[3] << 4;
        if (x == last_x[f] && y == last_y[f]) continue;
        printf("finger %d %s x=%d y=%d\n", f, last_x[f] < 0 ? "down" : "move", x, y);
        moves += last_x[f] >= 0;
        last_x[f] = x;
        last_y[f] = y;
    }
}

int main(void) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    signal(SIGINT, on_sigint);

    int vendor = 0x054c; // Sony
    CFMutableDictionaryRef match = IOServiceMatching(kIOHIDDeviceKey);
    CFNumberRef num = CFNumberCreate(NULL, kCFNumberIntType, &vendor);
    CFDictionarySetValue(match, CFSTR(kIOHIDVendorIDKey), num);
    io_service_t svc = IOServiceGetMatchingService(kIOMainPortDefault, match);
    if (!svc) { printf("No PS4 controller found. Connect it first.\n"); return 1; }
    IOHIDDeviceRef dev = IOHIDDeviceCreate(NULL, svc);
    IOReturn r = dev ? IOHIDDeviceOpen(dev, 0) : kIOReturnError;
    if (r) { printf("Could not open the controller: 0x%x\n", r); return 1; }

    static uint8_t buf[1024];
    IOHIDDeviceRegisterInputReportCallback(dev, buf, sizeof(buf), on_report, NULL);
    IOHIDDeviceScheduleWithRunLoop(dev, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);

    // Reading this report switches the controller to its full format
    uint8_t cal[41];
    CFIndex len = sizeof(cal);
    r = IOHIDDeviceGetReport(dev, kIOHIDReportTypeFeature, 0x05, cal, &len);
    if (r) printf("Switch request failed (0x%x). Turn the controller off and on, then retry.\n", r);
    else printf("Switch request accepted. Ctrl+C to finish.\n");

    while (!stop) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.1, false);

    printf("\n--- SUMMARY ---\nbasic reports:   %u\nfull reports:    %u  %s\n"
           "touchpad moves:  %u  %s\ntouchpad clicks: %u  %s\n",
           basic, full, full ? "OK" : "NONE", moves, moves ? "OK" : "NONE",
           clicks, clicks ? "OK" : "NONE");
    return 0;
}
