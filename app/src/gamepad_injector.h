#ifndef SC_GAMEPAD_INJECTOR_H
#define SC_GAMEPAD_INJECTOR_H

#include "common.h"

#include <stdbool.h>
#include <stdint.h>

#include "android/input.h"
#include "controller.h"
#include "gamepad_profile.h"
#include "input_events.h"
#include "util/tick.h"

struct sc_screen;

/**
 * Convert gamepad buttons and sticks to touch events, at the positions defined
 * by a profile.
 */
struct sc_gamepad_injector {
    struct sc_controller *controller;
    struct sc_screen *screen;
    const struct sc_gamepad_profile *profile;

    uint32_t gamepad_id; // the gamepad currently touching the device

    struct sc_gamepad_injector_touch {
        bool pressed;
        float x;
        float y;
    } touches[SC_GAMEPAD_CONTROL_COUNT];

    float axes[4]; // LEFTX, LEFTY, RIGHTX, RIGHTY in the range [-1; 1]
    bool triggers_pressed[2]; // L2, R2
    int skill_fan; // the control using the right stick, -1 if none
    // The right stick was used by a skill fan, and is not back to its center
    bool camera_blocked;
    sc_tick last_tick;
};

// Inject a touch event at a position relative to the displayed content
void
sc_gamepad_inject_touch(struct sc_controller *controller,
                        struct sc_screen *screen, uint64_t pointer_id,
                        enum android_motionevent_action action, float x,
                        float y);

void
sc_gamepad_injector_init(struct sc_gamepad_injector *injector,
                         struct sc_controller *controller,
                         struct sc_screen *screen,
                         const struct sc_gamepad_profile *profile);

void
sc_gamepad_injector_process_button(struct sc_gamepad_injector *injector,
                                   const struct sc_gamepad_button_event *event);

// The moves of the sticks are only applied on the next tick
void
sc_gamepad_injector_process_axis(struct sc_gamepad_injector *injector,
                                 const struct sc_gamepad_axis_event *event);

// Must be called periodically while the injector is active
void
sc_gamepad_injector_tick(struct sc_gamepad_injector *injector, sc_tick now);

// Indicate if the device is touched, or about to be
bool
sc_gamepad_injector_is_active(const struct sc_gamepad_injector *injector);

// Release all the touches, and consider that the sticks are released
void
sc_gamepad_injector_release(struct sc_gamepad_injector *injector);

#endif
