#ifndef SC_GAMEPAD_SNAPSHOT_H
#define SC_GAMEPAD_SNAPSHOT_H

#include "common.h"

struct sc_screen;

#ifdef __APPLE__
/**
 * Save the device picture (without the gamepad overlay) as a PNG file, in the
 * folder used by the macOS screenshots (--gamepad=touch)
 *
 * The file is written in the background, then the result is displayed as a
 * notice.
 */
void
sc_gamepad_snapshot_take(struct sc_screen *screen);

// Wait for the pending files to be written
void
sc_gamepad_snapshot_join(void);
#endif

#endif
