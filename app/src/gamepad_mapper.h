#ifndef SC_GAMEPAD_MAPPER_H
#define SC_GAMEPAD_MAPPER_H

#include "common.h"

#include <stdbool.h>
#include <stddef.h>

#include "coords.h"
#include "gamepad_profile.h"
#include "input_events.h"

// Radius of a marker, relative to the shortest side of the content
#define SC_GAMEPAD_MARKER_RADIUS 0.045f

/**
 * Edit a profile: select a control from the gamepad, and place it using the
 * mouse.
 *
 * The positions are relative to the displayed content, in the range [0; 1].
 */
struct sc_gamepad_mapper {
    struct sc_gamepad_profile *profile;
    const char *path; // NULL if there is no file to save to

    bool active;
    struct sc_gamepad_profile backup; // the profile before the changes

    int selected; // a control id, -1 if none
    bool armed; // the next click places the selected control
    enum sc_gamepad_control_type category; // type of the next control

    enum sc_gamepad_mapper_drag {
        SC_GAMEPAD_MAPPER_DRAG_NONE,
        SC_GAMEPAD_MAPPER_DRAG_MOVE,
        SC_GAMEPAD_MAPPER_DRAG_RESIZE,
    } drag;
    // Position of the control relative to the mouse
    float grab_x;
    float grab_y;

    bool has_cursor;
    float cursor_x;
    float cursor_y;

    bool axis_pushed[SC_GAMEPAD_AXIS_RIGHT_TRIGGER + 1];
    bool save_failed;
};

// The categories are numbered from 1 in the user interface
#define SC_GAMEPAD_MAPPER_CATEGORIES 4

struct sc_gamepad_mapper_rect {
    float x;
    float y;
    float w;
    float h;
};

void
sc_gamepad_mapper_init(struct sc_gamepad_mapper *mapper,
                       struct sc_gamepad_profile *profile, const char *path);

void
sc_gamepad_mapper_start(struct sc_gamepad_mapper *mapper);

// Save and leave. On failure, the mapper is still active.
bool
sc_gamepad_mapper_finish(struct sc_gamepad_mapper *mapper);

// Discard the changes and leave
void
sc_gamepad_mapper_cancel(struct sc_gamepad_mapper *mapper);

// Choose what to place next (index is from 0 to
// SC_GAMEPAD_MAPPER_CATEGORIES - 1)
void
sc_gamepad_mapper_select_category(struct sc_gamepad_mapper *mapper, int index);

// The categories can be clicked, unless the user is placing a control
bool
sc_gamepad_mapper_has_category_bar(const struct sc_gamepad_mapper *mapper);

struct sc_gamepad_mapper_rect
sc_gamepad_mapper_get_category_rect(struct sc_size content_size, int index);

// Return the label, and whether this category is the current one
const char *
sc_gamepad_mapper_get_category(const struct sc_gamepad_mapper *mapper,
                               int index, bool *current);

void
sc_gamepad_mapper_process_button(struct sc_gamepad_mapper *mapper,
                                 const struct sc_gamepad_button_event *event);

void
sc_gamepad_mapper_process_axis(struct sc_gamepad_mapper *mapper,
                               const struct sc_gamepad_axis_event *event);

void
sc_gamepad_mapper_mouse_down(struct sc_gamepad_mapper *mapper,
                             struct sc_size content_size, float x, float y);

void
sc_gamepad_mapper_mouse_move(struct sc_gamepad_mapper *mapper,
                             struct sc_size content_size, float x, float y);

void
sc_gamepad_mapper_mouse_up(struct sc_gamepad_mapper *mapper);

// Remove the selected control, or the one under the cursor if none is selected
void
sc_gamepad_mapper_remove(struct sc_gamepad_mapper *mapper,
                         struct sc_size content_size);

// Write what the user is expected to do
void
sc_gamepad_mapper_get_hint(const struct sc_gamepad_mapper *mapper,
                           char *buf, size_t size);

#endif
