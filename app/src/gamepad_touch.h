#ifndef SC_GAMEPAD_TOUCH_H
#define SC_GAMEPAD_TOUCH_H

#include "common.h"

#include <stdbool.h>
#include <stdint.h>

#include "controller.h"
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
};

struct sc_gamepad_touch_pointer {
    float x;
    float y;
    bool pressed;
};

void
sc_gamepad_touch_init(struct sc_gamepad_touch *gt,
                      struct sc_controller *controller,
                      struct sc_screen *screen, float speed);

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

// Release the active touch if the gamepad stopped reporting
void
sc_gamepad_touch_check_silence(struct sc_gamepad_touch *gt);

// Release the active touch (if any) and forget the finger
void
sc_gamepad_touch_release(struct sc_gamepad_touch *gt);

// Return false if the pointer must not be drawn
bool
sc_gamepad_touch_get_pointer(const struct sc_gamepad_touch *gt,
                             struct sc_gamepad_touch_pointer *pointer);

#endif
