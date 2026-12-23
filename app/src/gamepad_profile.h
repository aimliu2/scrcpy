#ifndef SC_GAMEPAD_PROFILE_H
#define SC_GAMEPAD_PROFILE_H

#include "common.h"

#include <stdbool.h>

#include "input_events.h"
#include "util/strbuf.h"

// The first values are the same as enum sc_gamepad_button
enum sc_gamepad_control_id {
    SC_GAMEPAD_CONTROL_L2 = SC_GAMEPAD_BUTTON_DPAD_RIGHT + 1,
    SC_GAMEPAD_CONTROL_R2,
    SC_GAMEPAD_CONTROL_LEFT_STICK,
    SC_GAMEPAD_CONTROL_RIGHT_STICK,
    SC_GAMEPAD_CONTROL_COUNT,
};

enum sc_gamepad_control_type {
    SC_GAMEPAD_CONTROL_TYPE_NONE, // not mapped
    SC_GAMEPAD_CONTROL_TYPE_TAP, // touch while the button is held
    SC_GAMEPAD_CONTROL_TYPE_STICK, // follow the stick around a center
    SC_GAMEPAD_CONTROL_TYPE_CAMERA, // repeated drags
    // Touch while the button is held, and follow the right stick around it. The
    // game uses the area where the touch is released, or cancels at the center.
    SC_GAMEPAD_CONTROL_TYPE_SKILL_FAN,
};

#define SC_GAMEPAD_RADIUS_MIN 0.03f
#define SC_GAMEPAD_RADIUS_MAX 1.f

struct sc_gamepad_control {
    enum sc_gamepad_control_type type;
    // Position in the displayed content, in the range [0; 1]
    float x;
    float y;
    // The following fields are not for TAP
    float radius; // relative to the shortest side of the content
    float dead_zone;
    float sensitivity; // only for CAMERA
};

/**
 * Positions of the touch controls of a game
 *
 * The file format accepts a list of layouts, so that several ones could be
 * supported in the future. For now, there must be exactly one.
 */
struct sc_gamepad_profile {
    char layout_name[32];
    struct sc_gamepad_control controls[SC_GAMEPAD_CONTROL_COUNT];
};

static inline bool
sc_gamepad_control_is_stick(int id) {
    return id == SC_GAMEPAD_CONTROL_LEFT_STICK
        || id == SC_GAMEPAD_CONTROL_RIGHT_STICK;
}

// Indicate if the control moves its touch inside a circle
static inline bool
sc_gamepad_control_has_radius(const struct sc_gamepad_control *control) {
    return control->type == SC_GAMEPAD_CONTROL_TYPE_STICK
        || control->type == SC_GAMEPAD_CONTROL_TYPE_CAMERA
        || control->type == SC_GAMEPAD_CONTROL_TYPE_SKILL_FAN;
}

// Name of the control in the profile file
const char *
sc_gamepad_control_get_name(int id);

void
sc_gamepad_profile_init(struct sc_gamepad_profile *profile);

// Initialize a control (not its position) with the default values
void
sc_gamepad_control_init(struct sc_gamepad_control *control, int id);

bool
sc_gamepad_profile_parse(struct sc_gamepad_profile *profile, const char *json);

bool
sc_gamepad_profile_serialize(const struct sc_gamepad_profile *profile,
                             struct sc_strbuf *buf);

// Profiles are stored in this directory (relative to the current directory), as
// "<slot>_<any name>.json"
#define SC_GAMEPAD_PROFILE_DIR "gamepad-profiles"
#define SC_GAMEPAD_PROFILE_SLOTS 4

/**
 * Get the path of the profile stored in a slot (from 1 to
 * SC_GAMEPAD_PROFILE_SLOTS)
 *
 * If there is none, write the path to use to create it (containing the current
 * date) and return false.
 */
bool
sc_gamepad_profile_find_slot(const char *dir, int slot, char *path,
                             size_t size);

// If the file does not exist, the resulting profile is empty
bool
sc_gamepad_profile_load(struct sc_gamepad_profile *profile, const char *path);

bool
sc_gamepad_profile_save(const struct sc_gamepad_profile *profile,
                        const char *path);

#endif
