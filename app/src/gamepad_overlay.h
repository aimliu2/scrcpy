#ifndef SC_GAMEPAD_OVERLAY_H
#define SC_GAMEPAD_OVERLAY_H

#include "common.h"

#include <SDL3/SDL_render.h>

#include "coords.h"
#include "gamepad_touch.h"

/**
 * Draw the markers of the gamepad controls (and the guidelines of the mapper)
 * over the content
 *
 * The rect is the content position, in physical pixels. The scale is the number
 * of physical pixels per window unit.
 */
void
sc_gamepad_overlay_render(const struct sc_gamepad_touch *gt,
                          SDL_Renderer *renderer, const SDL_FRect *rect,
                          struct sc_size content_size, float scale);

#endif
