#ifndef SC_GAMEPAD_MENU_H
#define SC_GAMEPAD_MENU_H

#include "common.h"

struct sc_screen;

enum sc_gamepad_menu_action {
    SC_GAMEPAD_MENU_ACTION_TOGGLE_MAPPER,
    SC_GAMEPAD_MENU_ACTION_CANCEL_MAPPER,
    SC_GAMEPAD_MENU_ACTION_TOGGLE_MARKERS,
    SC_GAMEPAD_MENU_ACTION_TAKE_SNAPSHOT,
    SC_GAMEPAD_MENU_ACTION_RENAME_PROFILE,
    // One action per profile slot
    SC_GAMEPAD_MENU_ACTION_SELECT_PROFILE_1,
};

#ifdef __APPLE__
/**
 * Add a "Gamepad" menu to the macOS menu bar (--gamepad=touch)
 *
 * The actions are posted as SC_EVENT_GAMEPAD_MENU events.
 */
void
sc_gamepad_menu_init(struct sc_screen *screen);

// Remove the menu. Must be called before the screen is destroyed.
void
sc_gamepad_menu_destroy(void);
#endif

#endif
