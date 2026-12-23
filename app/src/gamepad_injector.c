#include "gamepad_injector.h"

#include <assert.h>
#include <math.h>

#include "control_msg.h"
#include "screen.h"
#include "util/log.h"

#define SC_TRIGGER_PRESS_LEVEL 0.3f
#define SC_TRIGGER_RELEASE_LEVEL 0.2f

// An active stick is released a bit below its dead zone, so that it does not
// flicker at the edge
#define SC_STICK_RELEASE_RATIO 0.75f

#define SC_TICK_MAX_INTERVAL SC_TICK_FROM_MS(50)

void
sc_gamepad_inject_touch(struct sc_controller *controller,
                        struct sc_screen *screen, uint64_t pointer_id,
                        enum android_motionevent_action action, float x,
                        float y) {
    struct sc_control_msg msg = {
        .type = SC_CONTROL_MSG_TYPE_INJECT_TOUCH_EVENT,
        .inject_touch_event = {
            .action = action,
            .pointer_id = pointer_id,
            .position = {
                .screen_size = screen->frame_size,
                .point = sc_screen_convert_content_to_frame_coords(screen,
                            x * (screen->content_size.width - 1),
                            y * (screen->content_size.height - 1)),
            },
            .pressure = action == AMOTION_EVENT_ACTION_UP ? 0.f : 1.f,
        },
    };

    if (!sc_controller_push_msg(controller, &msg)) {
        LOGW("Could not request 'inject gamepad touch event'");
    }
}

void
sc_gamepad_injector_init(struct sc_gamepad_injector *injector,
                         struct sc_controller *controller,
                         struct sc_screen *screen,
                         const struct sc_gamepad_profile *profile) {
    *injector = (struct sc_gamepad_injector) {
        .controller = controller,
        .screen = screen,
        .profile = profile,
        .gamepad_id = SC_GAMEPAD_ID_INVALID,
        .skill_fan = -1,
    };
}

static void
sc_gamepad_injector_touch(struct sc_gamepad_injector *injector, int id,
                          enum android_motionevent_action action, float x,
                          float y) {
    struct sc_gamepad_injector_touch *touch = &injector->touches[id];
    touch->pressed = action != AMOTION_EVENT_ACTION_UP;
    touch->x = x;
    touch->y = y;
    sc_gamepad_inject_touch(injector->controller, injector->screen,
                            SC_POINTER_ID_GAMEPAD_CONTROL_FIRST + id, action,
                            x, y);
}

static void
sc_gamepad_injector_lift(struct sc_gamepad_injector *injector, int id) {
    struct sc_gamepad_injector_touch *touch = &injector->touches[id];
    if (touch->pressed) {
        sc_gamepad_injector_touch(injector, id, AMOTION_EVENT_ACTION_UP,
                                  touch->x, touch->y);
    }
}

static void
sc_gamepad_injector_reset_axes(struct sc_gamepad_injector *injector) {
    memset(injector->axes, 0, sizeof(injector->axes));
    memset(injector->triggers_pressed, 0, sizeof(injector->triggers_pressed));
    injector->camera_blocked = false;
}

// Return false if another gamepad is touching the device
static bool
sc_gamepad_injector_select_gamepad(struct sc_gamepad_injector *injector,
                                   uint32_t gamepad_id) {
    if (injector->gamepad_id != gamepad_id) {
        if (sc_gamepad_injector_is_active(injector)) {
            return false;
        }
        injector->gamepad_id = gamepad_id;
        // The state of the previous gamepad
        sc_gamepad_injector_reset_axes(injector);
    }
    return true;
}

// Read the axes of a stick, without the dead zone of the control. Return false
// if it is at rest.
static bool
sc_gamepad_injector_read_axes(const struct sc_gamepad_injector *injector,
                              int stick_id,
                              const struct sc_gamepad_control *control,
                              bool pressed, float *vx, float *vy) {
    const float *axes = &injector->axes[0];
    if (stick_id == SC_GAMEPAD_CONTROL_RIGHT_STICK) {
        axes = &injector->axes[2];
    }
    float len = sqrtf(axes[0] * axes[0] + axes[1] * axes[1]);
    float min = control->dead_zone;
    if (pressed) {
        min *= SC_STICK_RELEASE_RATIO;
    }
    if (len <= min) {
        return false;
    }

    float level = (MIN(len, 1.f) - control->dead_zone)
                / (1.f - control->dead_zone);
    level = MAX(level, 0.f);
    *vx = axes[0] / len * level;
    *vy = axes[1] / len * level;
    return true;
}

static bool
sc_gamepad_injector_read_stick(const struct sc_gamepad_injector *injector,
                               int id, float *vx, float *vy) {
    const struct sc_gamepad_control *control = &injector->profile->controls[id];
    return control->type != SC_GAMEPAD_CONTROL_TYPE_NONE
        && sc_gamepad_injector_read_axes(injector, id, control,
                                         injector->touches[id].pressed, vx, vy);
}

// Distances are relative to the shortest side of the content
static void
sc_gamepad_injector_get_units(const struct sc_gamepad_injector *injector,
                              float *unit_x, float *unit_y) {
    float w = injector->screen->content_size.width;
    float h = injector->screen->content_size.height;
    *unit_x = MIN(w, h) / w;
    *unit_y = MIN(w, h) / h;
}

// Move an active touch, if its position changed
static void
sc_gamepad_injector_move(struct sc_gamepad_injector *injector, int id, float x,
                         float y) {
    const struct sc_gamepad_injector_touch *touch = &injector->touches[id];
    assert(touch->pressed);
    if (x != touch->x || y != touch->y) {
        sc_gamepad_injector_touch(injector, id, AMOTION_EVENT_ACTION_MOVE, x,
                                  y);
    }
}

// Move an active touch inside the circle of its control
static void
sc_gamepad_injector_move_around(struct sc_gamepad_injector *injector, int id,
                                float vx, float vy) {
    const struct sc_gamepad_control *control = &injector->profile->controls[id];
    float unit_x, unit_y;
    sc_gamepad_injector_get_units(injector, &unit_x, &unit_y);
    float x = control->x + vx * control->radius * unit_x;
    float y = control->y + vy * control->radius * unit_y;
    sc_gamepad_injector_move(injector, id, CLAMP(x, 0.f, 1.f),
                             CLAMP(y, 0.f, 1.f));
}

static void
sc_gamepad_injector_aim_skill_fan(struct sc_gamepad_injector *injector) {
    int id = injector->skill_fan;
    float vx = 0.f;
    float vy = 0.f;
    sc_gamepad_injector_read_axes(injector, SC_GAMEPAD_CONTROL_RIGHT_STICK,
                                  &injector->profile->controls[id], true, &vx,
                                  &vy);
    sc_gamepad_injector_move_around(injector, id, vx, vy);
}

// Give the right stick back to the camera once it is at its center, so that the
// view does not move after a skill
static void
sc_gamepad_injector_unblock_camera(struct sc_gamepad_injector *injector) {
    float vx, vy;
    if (injector->skill_fan == -1
            && !sc_gamepad_injector_read_stick(injector,
                                               SC_GAMEPAD_CONTROL_RIGHT_STICK,
                                               &vx, &vy)) {
        injector->camera_blocked = false;
    }
}

static void
sc_gamepad_injector_set_skill_fan(struct sc_gamepad_injector *injector, int id,
                                  bool down) {
    if (down) {
        if (injector->skill_fan != -1) {
            // Only one at a time, they all use the same stick
            return;
        }
        const struct sc_gamepad_control *control =
            &injector->profile->controls[id];
        sc_gamepad_injector_lift(injector, SC_GAMEPAD_CONTROL_RIGHT_STICK);
        injector->skill_fan = id;
        injector->camera_blocked = true;
        sc_gamepad_injector_touch(injector, id, AMOTION_EVENT_ACTION_DOWN,
                                  control->x, control->y);
    } else if (injector->skill_fan == id) {
        // The stick may have moved since the last tick
        sc_gamepad_injector_aim_skill_fan(injector);
        sc_gamepad_injector_lift(injector, id);
        injector->skill_fan = -1;
        sc_gamepad_injector_unblock_camera(injector);
    }
}

static void
sc_gamepad_injector_set_button(struct sc_gamepad_injector *injector, int id,
                               bool down) {
    const struct sc_gamepad_control *control = &injector->profile->controls[id];
    if (control->type == SC_GAMEPAD_CONTROL_TYPE_SKILL_FAN) {
        sc_gamepad_injector_set_skill_fan(injector, id, down);
    } else if (!down) {
        sc_gamepad_injector_lift(injector, id);
    } else if (control->type == SC_GAMEPAD_CONTROL_TYPE_TAP
            && !injector->touches[id].pressed) {
        sc_gamepad_injector_touch(injector, id, AMOTION_EVENT_ACTION_DOWN,
                                  control->x, control->y);
    }
}

void
sc_gamepad_injector_process_button(struct sc_gamepad_injector *injector,
                                const struct sc_gamepad_button_event *event) {
    if (sc_gamepad_injector_select_gamepad(injector, event->gamepad_id)) {
        sc_gamepad_injector_set_button(injector, event->button,
                                       event->action == SC_ACTION_DOWN);
    }
}

void
sc_gamepad_injector_process_axis(struct sc_gamepad_injector *injector,
                                 const struct sc_gamepad_axis_event *event) {
    if (!sc_gamepad_injector_select_gamepad(injector, event->gamepad_id)) {
        return;
    }

    float value = MAX(event->value / 32767.f, -1.f);
    if (event->axis == SC_GAMEPAD_AXIS_LEFT_TRIGGER
            || event->axis == SC_GAMEPAD_AXIS_RIGHT_TRIGGER) {
        bool right = event->axis == SC_GAMEPAD_AXIS_RIGHT_TRIGGER;
        bool *pressed = &injector->triggers_pressed[right];
        float level = *pressed ? SC_TRIGGER_RELEASE_LEVEL
                               : SC_TRIGGER_PRESS_LEVEL;
        bool down = *pressed ? value > level : value >= level;
        if (down != *pressed) {
            *pressed = down;
            sc_gamepad_injector_set_button(injector,
                                           right ? SC_GAMEPAD_CONTROL_R2
                                                 : SC_GAMEPAD_CONTROL_L2, down);
        }
        return;
    }

    assert(event->axis >= 0
            && (size_t) event->axis < ARRAY_LEN(injector->axes));
    injector->axes[event->axis] = value;
    sc_gamepad_injector_unblock_camera(injector);
}

static void
sc_gamepad_injector_tick_stick(struct sc_gamepad_injector *injector, int id,
                               float seconds) {
    const struct sc_gamepad_control *control = &injector->profile->controls[id];
    struct sc_gamepad_injector_touch *touch = &injector->touches[id];

    float vx, vy;
    if (!sc_gamepad_injector_read_stick(injector, id, &vx, &vy)) {
        sc_gamepad_injector_lift(injector, id);
        return;
    }

    if (!touch->pressed) {
        sc_gamepad_injector_touch(injector, id, AMOTION_EVENT_ACTION_DOWN,
                                  control->x, control->y);
        if (control->type == SC_GAMEPAD_CONTROL_TYPE_CAMERA) {
            return; // start to move on the next tick
        }
    }

    if (control->type == SC_GAMEPAD_CONTROL_TYPE_STICK) {
        sc_gamepad_injector_move_around(injector, id, vx, vy);
        return;
    }

    assert(control->type == SC_GAMEPAD_CONTROL_TYPE_CAMERA);
    float unit_x, unit_y;
    sc_gamepad_injector_get_units(injector, &unit_x, &unit_y);
    // At sensitivity 1, a full push drags by the shortest side of the content
    // every second. The speed is quadratic, to allow small moves.
    float speed = sqrtf(vx * vx + vy * vy) * control->sensitivity;
    float x = touch->x + vx * speed * seconds * unit_x;
    float y = touch->y + vy * speed * seconds * unit_y;

    float dx = (x - control->x) / unit_x;
    float dy = (y - control->y) / unit_y;
    if (dx * dx + dy * dy > control->radius * control->radius
            || x < 0.f || x > 1.f || y < 0.f || y > 1.f) {
        // Start a new drag from the center
        sc_gamepad_injector_lift(injector, id);
        sc_gamepad_injector_touch(injector, id, AMOTION_EVENT_ACTION_DOWN,
                                  control->x, control->y);
        return;
    }

    sc_gamepad_injector_move(injector, id, x, y);
}

void
sc_gamepad_injector_tick(struct sc_gamepad_injector *injector, sc_tick now) {
    // Do not jump if the previous tick is old
    sc_tick interval = MIN(now - injector->last_tick, SC_TICK_MAX_INTERVAL);
    injector->last_tick = now;
    float seconds = (float) interval / SC_TICK_FREQ;

    sc_gamepad_injector_tick_stick(injector, SC_GAMEPAD_CONTROL_LEFT_STICK,
                                   seconds);
    if (injector->skill_fan != -1) {
        sc_gamepad_injector_aim_skill_fan(injector);
    } else if (!injector->camera_blocked) {
        sc_gamepad_injector_tick_stick(injector, SC_GAMEPAD_CONTROL_RIGHT_STICK,
                                       seconds);
    }
}

bool
sc_gamepad_injector_is_active(const struct sc_gamepad_injector *injector) {
    for (int i = 0; i < SC_GAMEPAD_CONTROL_COUNT; ++i) {
        if (injector->touches[i].pressed) {
            return true;
        }
    }
    float vx, vy;
    return sc_gamepad_injector_read_stick(injector,
                                          SC_GAMEPAD_CONTROL_LEFT_STICK, &vx,
                                          &vy)
        || sc_gamepad_injector_read_stick(injector,
                                          SC_GAMEPAD_CONTROL_RIGHT_STICK, &vx,
                                          &vy);
}

void
sc_gamepad_injector_release(struct sc_gamepad_injector *injector) {
    if (injector->skill_fan != -1) {
        // Cancel the skill instead of using it
        sc_gamepad_injector_move_around(injector, injector->skill_fan, 0.f,
                                        0.f);
        injector->skill_fan = -1;
    }
    for (int i = 0; i < SC_GAMEPAD_CONTROL_COUNT; ++i) {
        sc_gamepad_injector_lift(injector, i);
    }
    sc_gamepad_injector_reset_axes(injector);
}
