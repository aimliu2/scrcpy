#include "gamepad_touch.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_stdinc.h>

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

#define SC_NOTICE_DURATION SC_TICK_FROM_SEC(3)

#define SC_SILENCE_WARNING_DELAY SC_TICK_FROM_MS(500)
#define SC_SILENCE_RELEASE_DELAY SC_TICK_FROM_SEC(1)

static void
sc_gamepad_touch_inject(struct sc_gamepad_touch *gt,
                        enum android_motionevent_action action) {
    sc_gamepad_inject_touch(gt->controller, gt->screen,
                            SC_POINTER_ID_GAMEPAD_POINTER, action, gt->x,
                            gt->y);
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
    if (gt->mapper.active
            || !sc_gamepad_touch_select_gamepad(gt, gamepad_id)) {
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
    if (gt->mapper.active
            || !sc_gamepad_touch_select_gamepad(gt, gamepad_id)) {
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
    bool active = gt->pressed || sc_gamepad_injector_is_active(&gt->injector);
    if (active && gt->last_report
            && sc_tick_now() - gt->last_report >= SC_SILENCE_RELEASE_DELAY) {
        LOGW("The gamepad stopped responding, touches released");
        sc_gamepad_touch_release(gt);
    }
}

static void
sc_gamepad_touch_release_pointer(struct sc_gamepad_touch *gt) {
    sc_gamepad_touch_release_press(gt);
    gt->finger = -1;
}

void
sc_gamepad_touch_release(struct sc_gamepad_touch *gt) {
    sc_gamepad_touch_release_pointer(gt);
    sc_gamepad_injector_release(&gt->injector);
    gt->redraw = true;
}

void
sc_gamepad_touch_tick(struct sc_gamepad_touch *gt) {
    sc_gamepad_touch_check_silence(gt);

    sc_tick now = sc_tick_now();
    sc_gamepad_injector_tick(&gt->injector, now);

    if (gt->notice_deadline && now >= gt->notice_deadline) {
        gt->notice_deadline = 0;
        gt->redraw = true;
    }
}

bool
sc_gamepad_touch_needs_tick(const struct sc_gamepad_touch *gt) {
    return gt->mapper.active || gt->pressed || gt->notice_deadline
        || sc_gamepad_injector_is_active(&gt->injector);
}

void
sc_gamepad_touch_start_mapper(struct sc_gamepad_touch *gt) {
    sc_gamepad_touch_release(gt);
    if (gt->slot != 1 || !gt->custom_path) {
        // On failure, an error will be reported on save
        SDL_CreateDirectory(SC_GAMEPAD_PROFILE_DIR);
    }
    // The file may have been renamed by the user since it was loaded
    sc_gamepad_touch_find_profile(gt, gt->slot, gt->profile_path,
                                  sizeof(gt->profile_path));
    gt->naming.active = false;
    sc_gamepad_mapper_start(&gt->mapper);
}

bool
sc_gamepad_touch_find_profile(const struct sc_gamepad_touch *gt, int slot,
                              char *path, size_t size) {
    if (slot == 1 && gt->custom_path) {
        snprintf(path, size, "%s", gt->custom_path);
        return SDL_GetPathInfo(path, NULL);
    }
    return sc_gamepad_profile_find_slot(SC_GAMEPAD_PROFILE_DIR, slot, path,
                                        size);
}

static const char *
get_file_name(const char *path) {
    const char *sep = strrchr(path, '/');
    return sep ? sep + 1 : path;
}

void
sc_gamepad_touch_get_profile_name(const struct sc_gamepad_touch *gt, char *name,
                                  size_t size) {
    const char *file = get_file_name(gt->profile_path);
    if (gt->slot != 1 || !gt->custom_path) {
        file += 2; // skip "<slot>_"
    }
    size_t len = strlen(file);
    if (len >= 5 && !strcmp(&file[len - 5], ".json")) {
        len -= 5;
    }
    snprintf(name, size, "%.*s", (int) len, file);
}

static bool
is_name_char(char c) {
    // The overlay font and all the file systems support them
    return c >= ' ' && c <= '~' && !strchr("/\\:*?\"<>|", c);
}

void
sc_gamepad_touch_start_naming(struct sc_gamepad_touch *gt) {
    assert(gt->mapper.active);
    gt->naming.active = true;
    gt->naming.error = NULL;
    gt->naming.name[0] = '\0';

    char name[sizeof(gt->profile_path)];
    sc_gamepad_touch_get_profile_name(gt, name, sizeof(name));
    size_t len = strlen(name);
    bool is_default = len == 18 && !strncmp(name, "20", 2)
                   && !strcmp(&name[10], "_profile");
    bool editable = len < sizeof(gt->naming.name);
    for (size_t i = 0; i < len; ++i) {
        editable &= is_name_char(name[i]);
    }
    if (!is_default && editable) {
        strcpy(gt->naming.name, name);
    }
}

void
sc_gamepad_touch_naming_append(struct sc_gamepad_touch *gt, const char *text) {
    size_t len = strlen(gt->naming.name);
    for (; *text; ++text) {
        // Do not start with a space
        if (is_name_char(*text) && (len || *text != ' ')
                && len < sizeof(gt->naming.name) - 1) {
            gt->naming.name[len++] = *text;
        }
    }
    gt->naming.name[len] = '\0';
    gt->naming.error = NULL;
}

void
sc_gamepad_touch_naming_erase(struct sc_gamepad_touch *gt) {
    size_t len = strlen(gt->naming.name);
    if (len) {
        gt->naming.name[len - 1] = '\0';
    }
    gt->naming.error = NULL;
}

bool
sc_gamepad_touch_finish_naming(struct sc_gamepad_touch *gt) {
    assert(gt->naming.active);
    char *name = gt->naming.name;
    size_t len = strlen(name);
    while (len && name[len - 1] == ' ') {
        name[--len] = '\0';
    }
    if (!len) {
        // Keep the current name
        gt->naming.active = false;
        return true;
    }

    if (gt->slot == 1 && gt->custom_path) {
        gt->naming.error = "Name set by --gamepad-profile, cannot rename";
        return false;
    }

    char path[sizeof(gt->profile_path)];
    snprintf(path, sizeof(path), SC_GAMEPAD_PROFILE_DIR "/%d_%s.json", gt->slot,
             name);

    bool exists = SDL_GetPathInfo(gt->profile_path, NULL);
    // On case-insensitive file systems, the target may be the same file
    if (SDL_strcasecmp(path, gt->profile_path) && SDL_GetPathInfo(path, NULL)) {
        gt->naming.error = "This name is already used";
        return false;
    }

    // If there is no file yet, create it without the changes being edited,
    // because they could still be discarded
    bool ok = exists ? SDL_RenamePath(gt->profile_path, path)
                     : sc_gamepad_profile_save(&gt->mapper.backup, path);
    if (!ok) {
        LOGE("Could not rename gamepad profile to %s: %s", path,
             SDL_GetError());
        gt->naming.error = "Could not rename, see the terminal";
        return false;
    }

    LOGI("Gamepad profile renamed: %s", path);
    strcpy(gt->profile_path, path);
    gt->naming.active = false;
    return true;
}

void
sc_gamepad_touch_cancel_naming(struct sc_gamepad_touch *gt) {
    gt->naming.active = false;
}

void
sc_gamepad_touch_set_notice(struct sc_gamepad_touch *gt, const char *notice) {
    snprintf(gt->notice, sizeof(gt->notice), "%s", notice);
    gt->notice_deadline = sc_tick_now() + SC_NOTICE_DURATION;
    gt->redraw = true;
}

const char *
sc_gamepad_touch_get_notice(const struct sc_gamepad_touch *gt) {
    return gt->notice_deadline ? gt->notice : NULL;
}

bool
sc_gamepad_touch_select_profile(struct sc_gamepad_touch *gt, int slot) {
    bool editing = gt->mapper.active;
    if (editing && !sc_gamepad_mapper_finish(&gt->mapper)) {
        // The mapper reports the error
        return false;
    }

    sc_gamepad_touch_release(gt);
    gt->notice_deadline = sc_tick_now() + SC_NOTICE_DURATION;

    char path[sizeof(gt->profile_path)];
    bool exists = sc_gamepad_touch_find_profile(gt, slot, path, sizeof(path));
    struct sc_gamepad_profile profile;
    bool ok = sc_gamepad_profile_load(&profile, path);
    if (ok) {
        gt->slot = slot;
        gt->profile = profile;
        strcpy(gt->profile_path, path);
        snprintf(gt->notice, sizeof(gt->notice), "Profile %d: %.60s", slot,
                 exists ? get_file_name(path) : "empty");
    } else {
        // Keep the current profile
        snprintf(gt->notice, sizeof(gt->notice),
                 "Profile %d is invalid, see the terminal", slot);
    }

    if (editing) {
        sc_gamepad_touch_start_mapper(gt);
    }
    return ok;
}

bool
sc_gamepad_touch_get_pointer(const struct sc_gamepad_touch *gt,
                             struct sc_gamepad_touch_pointer *pointer) {
    if (!gt->last_activity || gt->mapper.active) {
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
        sc_gamepad_touch_release_pointer(gt);
    }
    if (event->gamepad_id == gt->injector.gamepad_id) {
        sc_gamepad_injector_release(&gt->injector);
    }
    gt->redraw = true;
}

static void
sc_gamepad_processor_process_gamepad_axis(struct sc_gamepad_processor *gp,
                                const struct sc_gamepad_axis_event *event) {
    struct sc_gamepad_touch *gt = DOWNCAST(gp);
    if (gt->naming.active) {
        // Only the keyboard is used
    } else if (gt->mapper.active) {
        sc_gamepad_mapper_process_axis(&gt->mapper, event);
    } else {
        sc_gamepad_injector_process_axis(&gt->injector, event);
    }
}

static void
sc_gamepad_processor_process_gamepad_button(struct sc_gamepad_processor *gp,
                                const struct sc_gamepad_button_event *event) {
    struct sc_gamepad_touch *gt = DOWNCAST(gp);
    if (gt->naming.active) {
        // Only the keyboard is used
    } else if (gt->mapper.active) {
        sc_gamepad_mapper_process_button(&gt->mapper, event);
    } else {
        sc_gamepad_injector_process_button(&gt->injector, event);
    }
    gt->redraw = true;
}

bool
sc_gamepad_touch_init(struct sc_gamepad_touch *gt,
                      struct sc_controller *controller,
                      struct sc_screen *screen, float speed,
                      const char *profile_path) {
    assert(speed > 0);

    *gt = (struct sc_gamepad_touch) {
        .controller = controller,
        .screen = screen,
        .speed = speed,
        .x = 0.5f,
        .y = 0.5f,
        .gamepad_id = SC_GAMEPAD_ID_INVALID,
        .finger = -1,
        .markers_visible = true,
        .shortcut_mod_name = "MOD",
        .custom_path = profile_path,
        .slot = 1,
    };

    if (profile_path && strlen(profile_path) >= sizeof(gt->profile_path)) {
        LOGE("The gamepad profile path is too long");
        return false;
    }
    sc_gamepad_touch_find_profile(gt, gt->slot, gt->profile_path,
                                  sizeof(gt->profile_path));
    if (!sc_gamepad_profile_load(&gt->profile, gt->profile_path)) {
        return false;
    }

    sc_gamepad_injector_init(&gt->injector, controller, screen, &gt->profile);
    sc_gamepad_mapper_init(&gt->mapper, &gt->profile, gt->profile_path);

    static const struct sc_gamepad_processor_ops ops = {
        .process_gamepad_added = sc_gamepad_processor_process_gamepad_added,
        .process_gamepad_removed = sc_gamepad_processor_process_gamepad_removed,
        .process_gamepad_axis = sc_gamepad_processor_process_gamepad_axis,
        .process_gamepad_button = sc_gamepad_processor_process_gamepad_button,
    };

    gt->gamepad_processor.ops = &ops;
    return true;
}

void
sc_gamepad_touch_destroy(struct sc_gamepad_touch *gt) {
    if (gt->mapper.active) {
        // Do not lose the changes if the device is disconnected or if scrcpy is
        // closed
        sc_gamepad_mapper_finish(&gt->mapper);
    }
}
