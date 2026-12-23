#ifndef SC_GAMEPAD_TOUCH_H
#define SC_GAMEPAD_TOUCH_H

#include "common.h"

#include <stdbool.h>
#include <stdint.h>

#include "controller.h"
#include "gamepad_mapper.h"
#include "gamepad_injector.h"
#include "gamepad_profile.h"
#include "input_events.h"
#include "trait/gamepad_processor.h"
#include "util/tick.h"

struct sc_screen;

/**
 * Convert gamepad inputs to touch events, for games without gamepad support.
 *
 * The touchpad moves a pointer, drawn only on the computer. Pressing the
 * touchpad touches the device at the pointer position.
 *
 * The buttons and sticks touch the positions defined by a profile, which can be
 * edited by the mapper.
 *
 * All functions must be called from the main thread.
 */
struct sc_gamepad_touch {
    struct sc_gamepad_processor gamepad_processor; // gamepad processor trait

    struct sc_controller *controller;
    struct sc_screen *screen;
    float speed;

    // Pointer position in the displayed content, in the range [0; 1], so that
    // it does not depend on the window size
    float x;
    float y;

    uint32_t gamepad_id; // the gamepad currently using the pointer
    int finger; // the finger moving the pointer, -1 if none
    // Last position of this finger on the touchpad, in the range [0; 1]
    float finger_x;
    float finger_y;

    bool pressed; // a touch is active on the device
    bool dragging; // the finger moved enough since it was pressed
    bool press_anchored; // press_x and press_y are set
    float press_x;
    float press_y;

    sc_tick last_activity; // 0 if the pointer has never been used
    sc_tick last_report; // 0 if the gamepad does not report continuously

    const char *custom_path; // replaces the first slot, may be NULL
    int slot; // from 1 to SC_GAMEPAD_PROFILE_SLOTS
    char profile_path[1024];
    struct sc_gamepad_profile profile;
    struct sc_gamepad_injector injector;
    struct sc_gamepad_mapper mapper;

    bool markers_visible; // while playing
    // Edition of the profile name, only if the mapper is active
    struct sc_gamepad_touch_naming {
        bool active;
        char name[41];
        const char *error; // NULL if none
    } naming;

    char notice[96]; // temporary message while playing
    sc_tick notice_deadline;
    bool redraw; // the overlay changed since the last rendering
    const char *shortcut_mod_name; // for display
};

struct sc_gamepad_touch_pointer {
    float x;
    float y;
    bool pressed;
};

// Load the first profile. If profile_path is not NULL, it is used in place of
// the first slot. Return false if the profile is invalid.
bool
sc_gamepad_touch_init(struct sc_gamepad_touch *gt,
                      struct sc_controller *controller,
                      struct sc_screen *screen, float speed,
                      const char *profile_path);

// Save the profile if it is being edited
void
sc_gamepad_touch_destroy(struct sc_gamepad_touch *gt);

// x and y are in the range [0; 1]
void
sc_gamepad_touch_process_touchpad(struct sc_gamepad_touch *gt,
                                  uint32_t gamepad_id, int finger,
                                  enum sc_touch_action action, float x,
                                  float y);

void
sc_gamepad_touch_process_touchpad_button(struct sc_gamepad_touch *gt,
                                         uint32_t gamepad_id, bool down);

// Must be called on every report of a gamepad which reports continuously
void
sc_gamepad_touch_process_report(struct sc_gamepad_touch *gt);

// Release the active touches if the gamepad stopped reporting
void
sc_gamepad_touch_check_silence(struct sc_gamepad_touch *gt);

// Release the active touches (if any), and forget the finger and the sticks
void
sc_gamepad_touch_release(struct sc_gamepad_touch *gt);

// Must be called periodically as long as sc_gamepad_touch_needs_tick()
void
sc_gamepad_touch_tick(struct sc_gamepad_touch *gt);

bool
sc_gamepad_touch_needs_tick(const struct sc_gamepad_touch *gt);

void
sc_gamepad_touch_start_mapper(struct sc_gamepad_touch *gt);

// Return false if the profile does not exist yet
bool
sc_gamepad_touch_find_profile(const struct sc_gamepad_touch *gt, int slot,
                              char *path, size_t size);

// Load another profile (or reload the current one). If the mapper is active,
// save the changes first, then edit the new one.
bool
sc_gamepad_touch_select_profile(struct sc_gamepad_touch *gt, int slot);

// Name of the current profile, without the slot and the extension
void
sc_gamepad_touch_get_profile_name(const struct sc_gamepad_touch *gt, char *name,
                                  size_t size);

// Start editing the profile name (the mapper must be active)
void
sc_gamepad_touch_start_naming(struct sc_gamepad_touch *gt);

// Append to the name (the unsupported characters are ignored)
void
sc_gamepad_touch_naming_append(struct sc_gamepad_touch *gt, const char *text);

// Remove the last character
void
sc_gamepad_touch_naming_erase(struct sc_gamepad_touch *gt);

// Rename the file immediately (or create it). On failure, the name is still
// being edited.
bool
sc_gamepad_touch_finish_naming(struct sc_gamepad_touch *gt);

void
sc_gamepad_touch_cancel_naming(struct sc_gamepad_touch *gt);

// Display a temporary message
void
sc_gamepad_touch_set_notice(struct sc_gamepad_touch *gt, const char *notice);

// Return NULL if there is no message to display
const char *
sc_gamepad_touch_get_notice(const struct sc_gamepad_touch *gt);

// Return false if the pointer must not be drawn
bool
sc_gamepad_touch_get_pointer(const struct sc_gamepad_touch *gt,
                             struct sc_gamepad_touch_pointer *pointer);

#endif
