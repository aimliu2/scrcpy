// Live PS4 gamepad/touchpad test. Ctrl+C prints a summary.
// --sensors: turn on the motion sensors, which makes SDL read the calibration
// data. That may switch a Bluetooth pad to its full format (with touchpad data).
#include <SDL3/SDL.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>

static volatile sig_atomic_t stop;
static void on_sigint(int s) { (void) s; stop = 1; }

static const char *conn(SDL_Gamepad *g) {
    switch (SDL_GetGamepadConnectionState(g)) {
        case SDL_JOYSTICK_CONNECTION_WIRED: return "USB";
        case SDL_JOYSTICK_CONNECTION_WIRELESS: return "Bluetooth";
        default: return "unknown";
    }
}

int main(int argc, char **argv) {
    bool sensors = argc == 2 && !strcmp(argv[1], "--sensors");
    if (argc > 1 && !sensors) {
        fprintf(stderr, "Usage: %s [--sensors]\n", argv[0]);
        return 1;
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    // Over Bluetooth, a PS4 pad only sends touchpad data in enhanced mode
    SDL_SetHint(SDL_HINT_JOYSTICK_ENHANCED_REPORTS, "1");
    if (!SDL_Init(SDL_INIT_GAMEPAD)) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    signal(SIGINT, on_sigint);
    printf("Waiting for a gamepad... (Ctrl+C to finish)\n");

    unsigned moves = 0, clicks = 0, buttons = 0, sticks = 0;
    bool seen = false;
    // Sensor data arrives constantly, so a gap in it means the pad went silent
    unsigned motion = 0;
    Uint64 last_motion = 0, longest_gap = 0, started = SDL_GetTicks();
    bool frozen = false;
    Uint64 last_axis = 0;
    Uint64 connected_at = 0; // 0 once input arrives or the hint is shown
    while (!stop) {
        if (connected_at && SDL_GetTicks() - connected_at > 8000) {
            connected_at = 0;
            printf("NO INPUT for 8s. If you are pressing buttons, the controller is "
                   "connected but not sending data.\n"
                   "See Troubleshooting in README.md.\n");
        }
        if (last_motion) {
            Uint64 gap = SDL_GetTicks() - last_motion;
            longest_gap = SDL_max(longest_gap, gap);
            if (gap > 2000 && !frozen) {
                frozen = true;
                printf("FROZEN: no sensor data for 2s\n");
            }
        }
        SDL_Event e;
        if (!SDL_WaitEventTimeout(&e, 100)) continue;
        switch (e.type) {
            case SDL_EVENT_GAMEPAD_ADDED: {
                SDL_Gamepad *g = SDL_OpenGamepad(e.gdevice.which);
                if (!g) { printf("Open failed: %s\n", SDL_GetError()); break; }
                seen = true;
                connected_at = SDL_GetTicks();
                printf("CONNECTED %s | %s | touchpads: %d\n",
                       SDL_GetGamepadName(g), conn(g),
                       SDL_GetNumGamepadTouchpads(g));
                if (sensors) {
                    bool ok = SDL_SetGamepadSensorEnabled(g, SDL_SENSOR_GYRO, true);
                    printf("Motion sensors: %s\n", ok ? "requested" : SDL_GetError());
                }
                break;
            }
            case SDL_EVENT_GAMEPAD_REMOVED:
                printf("DISCONNECTED\n");
                last_motion = 0;
                frozen = false;
                SDL_CloseGamepad(SDL_GetGamepadFromID(e.gdevice.which));
                break;
            case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            case SDL_EVENT_GAMEPAD_BUTTON_UP:
                connected_at = 0;
                if (e.gbutton.down) {
                    ++buttons;
                    clicks += e.gbutton.button == SDL_GAMEPAD_BUTTON_TOUCHPAD;
                }
                printf("BUTTON %s %s\n",
                       SDL_GetGamepadStringForButton(e.gbutton.button),
                       e.gbutton.down ? "down" : "up");
                break;
            case SDL_EVENT_GAMEPAD_AXIS_MOTION:
                if (SDL_abs(e.gaxis.value) < 8000) break;
                connected_at = 0;
                ++sticks;
                if (SDL_GetTicks() - last_axis < 100) break;
                last_axis = SDL_GetTicks();
                printf("AXIS %s %.2f\n", SDL_GetGamepadStringForAxis(e.gaxis.axis),
                       e.gaxis.value / 32767.0);
                break;
            case SDL_EVENT_GAMEPAD_TOUCHPAD_DOWN:
            case SDL_EVENT_GAMEPAD_TOUCHPAD_MOTION:
            case SDL_EVENT_GAMEPAD_TOUCHPAD_UP:
                connected_at = 0;
                moves += e.type == SDL_EVENT_GAMEPAD_TOUCHPAD_MOTION;
                printf("TOUCHPAD finger %d %s x=%.3f y=%.3f\n", (int) e.gtouchpad.finger,
                       e.type == SDL_EVENT_GAMEPAD_TOUCHPAD_DOWN ? "down" :
                       e.type == SDL_EVENT_GAMEPAD_TOUCHPAD_UP ? "up" : "move",
                       e.gtouchpad.x, e.gtouchpad.y);
                break;
            case SDL_EVENT_GAMEPAD_SENSOR_UPDATE:
                if (!motion++) printf("Sensor data is arriving.\n");
                if (frozen) printf("Sensor data is back.\n");
                frozen = false;
                last_motion = SDL_GetTicks();
                break;
            case SDL_EVENT_QUIT: stop = 1; break;
        }
    }
    printf("\n--- SUMMARY ---\ngamepad found:      %s\nbutton presses:     %u\n"
           "stick/trigger moves: %u\ntouchpad moves:     %u  %s\ntouchpad clicks:    %u  %s\n",
           seen ? "yes" : "NO", buttons, sticks, moves, moves ? "OK" : "NONE",
           clicks, clicks ? "OK" : "NONE");
    printf("time:               %.1f min\n", (SDL_GetTicks() - started) / 60000.0);
    if (sensors)
        printf("sensor updates:     %u  %s\nlongest silence:    %.1f s\n",
               motion, motion ? "OK" : "NONE", longest_gap / 1000.0);
    SDL_Quit();
    return 0;
}
