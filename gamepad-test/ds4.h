// Direct PS4 (DualShock 4) reader for macOS over Bluetooth. Does not use SDL.
#ifndef DS4_H
#define DS4_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    DS4_SQUARE = 1 << 4, DS4_CROSS = 1 << 5, DS4_CIRCLE = 1 << 6, DS4_TRIANGLE = 1 << 7,
    DS4_L1 = 1 << 8, DS4_R1 = 1 << 9, DS4_L2 = 1 << 10, DS4_R2 = 1 << 11,
    DS4_SHARE = 1 << 12, DS4_OPTIONS = 1 << 13, DS4_L3 = 1 << 14, DS4_R3 = 1 << 15,
    DS4_PS = 1 << 16, DS4_PAD = 1 << 17,
};

struct ds4_touch { bool down; uint8_t id; int x, y; }; // x: 0-1919, y: 0-942

struct ds4_state {
    uint32_t buttons;         // DS4_* flags
    uint8_t dpad;             // 0=up, then clockwise to 7; 8=released
    uint8_t lx, ly, rx, ry;   // 128 = center
    uint8_t l2, r2;
    int battery;              // approximate %, -1 if the pad reports an error
    bool cable;               // USB power connected
    struct ds4_touch touch[2];
};

// Decode a full-format Bluetooth report (0x11). Returns false for other reports.
bool ds4_decode(const uint8_t *d, size_t len, struct ds4_state *out);

struct ds4_callbacks { // called from the reader thread
    void (*on_state)(const struct ds4_state *state, void *userdata);
    void (*on_status)(const char *status, bool connected, void *userdata);
    void *userdata;
};

// Starts a thread which connects, reads and reconnects until the process exits
bool ds4_start(const struct ds4_callbacks *cbs);
#endif
