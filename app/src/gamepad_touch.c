#include "gamepad_touch.h"

#include <assert.h>
#include <math.h>

#include "android/input.h"
#include "control_msg.h"
#include "screen.h"
#include "util/log.h"

/** Downcast gamepad processor to sc_gamepad_touch */
#define DOWNCAST(GP) container_of(GP, struct sc_gamepad_touch, gamepad_processor)

// Height of a touchpad relative to its width (PS4: 1920x942)
#define SC_TOUCHPAD_RATIO 0.49f

// Ignore small moves after a press (relative to the touchpad width), so that a
// tap does not slip
#define SC_PRESS_SLOP 0.016f

#define SC_POINTER_HIDE_DELAY SC_TICK_FROM_SEC(2)

#define SC_SILENCE_WARNING_DELAY SC_TICK_FROM_MS(500)
#define SC_SILENCE_RELEASE_DELAY SC_TICK_FROM_SEC(1)

static void
sc_gamepad_touch_inject(struct sc_gamepad_touch *gt,
                        enum android_motionevent_action action) {
    struct sc_screen *screen = gt->screen;

    struct sc_control_msg msg = {
        .type = SC_CONTROL_MSG_TYPE_INJECT_TOUCH_EVENT,
        .inject_touch_event = {
            .action = action,
            .pointer_id = SC_POINTER_ID_GAMEPAD_POINTER,
            .position = {
                .screen_size = screen->frame_size,
                .point = sc_screen_convert_content_to_frame_coords(screen,
                            gt->x * (screen->content_size.width - 1),
                            gt->y * (screen->content_size.height - 1)),
            },
            .pressure = action == AMOTION_EVENT_ACTION_UP ? 0.f : 1.f,
        },
    };

    if (!sc_controller_push_msg(gt->controller, &msg)) {
        LOGW("Could not request 'inject gamepad touch event'");
    }
}

static void
sc_gamepad_touch_move(struct sc_gamepad_touch *gt, float dx, float dy) {
    // At speed 1, sliding over the whole touchpad width moves the pointer by
    // the longest side of the content. The scale must be the same in both
    // directions.
    float w = gt->screen->content_size.width;
    float h = gt->screen->content_size.height;
    float scale = gt->speed * MAX(w, h);
    gt->x = CLAMP(gt->x + dx * scale / w, 0.f, 1.f);
    gt->y = CLAMP(gt->y + dy * SC_TOUCHPAD_RATIO * scale / h, 0.f, 1.f);
}

// Return false if another gamepad is using the pointer
static bool
sc_gamepad_touch_select_gamepad(struct sc_gamepad_touch *gt,
                                uint32_t gamepad_id) {
    if (gt->gamepad_id != gamepad_id) {
        if (gt->pressed || gt->finger != -1) {
            return false;
        }
        gt->gamepad_id = gamepad_id;
    }
    return true;
}

static void
sc_gamepad_touch_set_finger(struct sc_gamepad_touch *gt, int finger, float x,
                            float y) {
    gt->finger = finger;
    gt->finger_x = x;
    gt->finger_y = y;
    if (gt->pressed && !gt->press_anchored) {
        gt->press_x = x;
        gt->press_y = y;
        gt->press_anchored = true;
    }
}

void
sc_gamepad_touch_process_touchpad(struct sc_gamepad_touch *gt,
                                  uint32_t gamepad_id, int finger,
                                  enum sc_touch_action action, float x,
                                  float y) {
    if (!sc_gamepad_touch_select_gamepad(gt, gamepad_id)) {
        return;
    }

    if (action == SC_TOUCH_ACTION_UP) {
        if (finger == gt->finger) {
            gt->finger = -1;
            gt->last_activity = sc_tick_now();
        }
        return;
    }

    if (gt->finger == -1) {
        // Landing a finger never moves the pointer. This also handles a move
        // without a previous down event (the finger was already there).
        sc_gamepad_touch_set_finger(gt, finger, x, y);
        gt->last_activity = sc_tick_now();
        return;
    }

    if (finger != gt->finger) {
        // Only one finger moves the pointer
        return;
    }

    gt->last_activity = sc_tick_now();

    if (gt->pressed && !gt->dragging) {
        float dist = fabsf(x - gt->press_x)
                   + fabsf(y - gt->press_y) * SC_TOUCHPAD_RATIO;
        if (dist > SC_PRESS_SLOP) {
            // Start from here, without a jump
            gt->dragging = true;
        }
    } else {
        sc_gamepad_touch_move(gt, x - gt->finger_x, y - gt->finger_y);
        if (gt->pressed) {
            sc_gamepad_touch_inject(gt, AMOTION_EVENT_ACTION_MOVE);
        }
    }

    gt->finger_x = x;
    gt->finger_y = y;
}

static void
sc_gamepad_touch_release_press(struct sc_gamepad_touch *gt) {
    if (gt->pressed) {
        gt->pressed = false;
        sc_gamepad_touch_inject(gt, AMOTION_EVENT_ACTION_UP);
    }
}

void
sc_gamepad_touch_process_touchpad_button(struct sc_gamepad_touch *gt,
                                         uint32_t gamepad_id, bool down) {
    if (!sc_gamepad_touch_select_gamepad(gt, gamepad_id)) {
        return;
    }

    if (down == gt->pressed) {
        // The touch may have been released for another reason
        return;
    }

    gt->last_activity = sc_tick_now();

    if (!down) {
        sc_gamepad_touch_release_press(gt);
        return;
    }

    gt->pressed = true;
    gt->dragging = false;
    gt->press_anchored = gt->finger != -1;
    gt->press_x = gt->finger_x;
    gt->press_y = gt->finger_y;
    sc_gamepad_touch_inject(gt, AMOTION_EVENT_ACTION_DOWN);
}

void
sc_gamepad_touch_process_report(struct sc_gamepad_touch *gt) {
    sc_tick now = sc_tick_now();
    if (gt->last_report
            && now - gt->last_report >= SC_SILENCE_WARNING_DELAY) {
        LOGW("The gamepad sent nothing for %" PRItick " ms",
             SC_TICK_TO_MS(now - gt->last_report));
    }
    gt->last_report = now;
}

void
sc_gamepad_touch_check_silence(struct sc_gamepad_touch *gt) {
    if (gt->pressed && gt->last_report
            && sc_tick_now() - gt->last_report >= SC_SILENCE_RELEASE_DELAY) {
        LOGW("The gamepad stopped responding, touch released");
        sc_gamepad_touch_release(gt);
    }
}

void
sc_gamepad_touch_release(struct sc_gamepad_touch *gt) {
    sc_gamepad_touch_release_press(gt);
    gt->finger = -1;
}

bool
sc_gamepad_touch_get_pointer(const struct sc_gamepad_touch *gt,
                             struct sc_gamepad_touch_pointer *pointer) {
    if (!gt->last_activity) {
        return false;
    }

    // A finger resting on the touchpad does not generate events
    if (!gt->pressed
            && sc_tick_now() - gt->last_activity >= SC_POINTER_HIDE_DELAY) {
        return false;
    }

    pointer->x = gt->x;
    pointer->y = gt->y;
    pointer->pressed = gt->pressed;
    return true;
}

static void
sc_gamepad_processor_process_gamepad_added(struct sc_gamepad_processor *gp,
                                const struct sc_gamepad_device_event *event) {
    (void) event;
    struct sc_gamepad_touch *gt = DOWNCAST(gp);
    gt->last_report = 0;
}

static void
sc_gamepad_processor_process_gamepad_removed(struct sc_gamepad_processor *gp,
                                const struct sc_gamepad_device_event *event) {
    struct sc_gamepad_touch *gt = DOWNCAST(gp);
    gt->last_report = 0;
    if (event->gamepad_id == gt->gamepad_id) {
        sc_gamepad_touch_release(gt);
    }
}

static void
sc_gamepad_processor_process_gamepad_axis(struct sc_gamepad_processor *gp,
                                const struct sc_gamepad_axis_event *event) {
    // Not mapped yet
    (void) gp;
    (void) event;
}

static void
sc_gamepad_processor_process_gamepad_button(struct sc_gamepad_processor *gp,
                                const struct sc_gamepad_button_event *event) {
    // Not mapped yet
    (void) gp;
    (void) event;
}

void
sc_gamepad_touch_init(struct sc_gamepad_touch *gt,
                      struct sc_controller *controller,
                      struct sc_screen *screen, float speed) {
    assert(speed > 0);

    *gt = (struct sc_gamepad_touch) {
        .controller = controller,
        .screen = screen,
        .speed = speed,
        .x = 0.5f,
        .y = 0.5f,
        .gamepad_id = SC_GAMEPAD_ID_INVALID,
        .finger = -1,
    };

    static const struct sc_gamepad_processor_ops ops = {
        .process_gamepad_added = sc_gamepad_processor_process_gamepad_added,
        .process_gamepad_removed = sc_gamepad_processor_process_gamepad_removed,
        .process_gamepad_axis = sc_gamepad_processor_process_gamepad_axis,
        .process_gamepad_button = sc_gamepad_processor_process_gamepad_button,
    };

    gt->gamepad_processor.ops = &ops;
}
