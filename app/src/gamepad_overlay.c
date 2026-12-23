#include "gamepad_overlay.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define SC_CIRCLE_SEGMENTS 48
#define SC_GRID_DIVISIONS 10

static const char *const labels[] = {
    [SC_GAMEPAD_BUTTON_SOUTH] = "X",
    [SC_GAMEPAD_BUTTON_EAST] = "O",
    [SC_GAMEPAD_BUTTON_WEST] = "SQ",
    [SC_GAMEPAD_BUTTON_NORTH] = "TRI",
    [SC_GAMEPAD_BUTTON_BACK] = "SHR",
    [SC_GAMEPAD_BUTTON_GUIDE] = "PS",
    [SC_GAMEPAD_BUTTON_START] = "OPT",
    [SC_GAMEPAD_BUTTON_LEFT_STICK] = "L3",
    [SC_GAMEPAD_BUTTON_RIGHT_STICK] = "R3",
    [SC_GAMEPAD_BUTTON_LEFT_SHOULDER] = "L1",
    [SC_GAMEPAD_BUTTON_RIGHT_SHOULDER] = "R1",
    [SC_GAMEPAD_BUTTON_DPAD_UP] = "UP",
    [SC_GAMEPAD_BUTTON_DPAD_DOWN] = "DN",
    [SC_GAMEPAD_BUTTON_DPAD_LEFT] = "LT",
    [SC_GAMEPAD_BUTTON_DPAD_RIGHT] = "RT",
    [SC_GAMEPAD_CONTROL_L2] = "L2",
    [SC_GAMEPAD_CONTROL_R2] = "R2",
    [SC_GAMEPAD_CONTROL_LEFT_STICK] = "LS",
    [SC_GAMEPAD_CONTROL_RIGHT_STICK] = "RS",
};

static_assert(ARRAY_LEN(labels) == SC_GAMEPAD_CONTROL_COUNT, "Missing label");

static const SDL_FColor COLOR_DARK = {0.f, 0.f, 0.f, 1.f};
static const SDL_FColor COLOR_WHITE = {1.f, 1.f, 1.f, 1.f};
static const SDL_FColor COLOR_SELECTED = {1.f, 0.9f, 0.f, 1.f};

static void
set_color(SDL_Renderer *renderer, SDL_FColor color, float alpha) {
    SDL_SetRenderDrawColorFloat(renderer, color.r, color.g, color.b, alpha);
}

// Draw a disc if inner is 0, a ring otherwise
static void
draw_ring(SDL_Renderer *renderer, float x, float y, float inner, float outer,
          SDL_FColor color, float alpha) {
    SDL_Vertex vertices[2 * (SC_CIRCLE_SEGMENTS + 1)];
    int indices[6 * SC_CIRCLE_SEGMENTS];
    color.a = alpha;
    for (int i = 0; i <= SC_CIRCLE_SEGMENTS; ++i) {
        float angle = i * 2 * SDL_PI_F / SC_CIRCLE_SEGMENTS;
        float c = cosf(angle);
        float s = sinf(angle);
        vertices[2 * i] = (SDL_Vertex) {
            .position = {x + c * inner, y + s * inner},
            .color = color,
        };
        vertices[2 * i + 1] = (SDL_Vertex) {
            .position = {x + c * outer, y + s * outer},
            .color = color,
        };
    }
    for (int i = 0; i < SC_CIRCLE_SEGMENTS; ++i) {
        int *p = &indices[6 * i];
        p[0] = 2 * i;
        p[1] = p[3] = 2 * i + 1;
        p[2] = p[4] = 2 * i + 2;
        p[5] = 2 * i + 3;
    }
    SDL_RenderGeometry(renderer, NULL, vertices, ARRAY_LEN(vertices), indices,
                       ARRAY_LEN(indices));
}

// Draw a text centered on (x, y), char_size is in physical pixels
static void
draw_text(SDL_Renderer *renderer, const char *text, float x, float y,
          float char_size, SDL_FColor color, float alpha) {
    float zoom = char_size / SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE;
    SDL_SetRenderScale(renderer, zoom, zoom);
    set_color(renderer, color, alpha);
    SDL_RenderDebugText(renderer, (x - strlen(text) * char_size / 2) / zoom,
                        (y - char_size / 2) / zoom, text);
    SDL_SetRenderScale(renderer, 1.f, 1.f);
}

static void
draw_banner(SDL_Renderer *renderer, const SDL_FRect *rect, const char *line1,
            const char *line2, bool bottom, float scale) {
    size_t len = MAX(strlen(line1), strlen(line2));
    // Shrink the text if it does not fit
    float size = MIN(10 * scale, rect->w * 0.96f / len);
    float x = rect->x + rect->w / 2;
    float y = bottom ? rect->y + rect->h - 4 * size : rect->y + size;

    SDL_FRect bg = {
        x - (len + 1) * size / 2, y - size / 2, (len + 1) * size,
        (*line2 ? 4 : 2.2f) * size,
    };
    set_color(renderer, COLOR_DARK, 0.75f);
    SDL_RenderFillRect(renderer, &bg);
    draw_text(renderer, line1, x, y + size * 0.6f, size, COLOR_SELECTED, 1.f);
    draw_text(renderer, line2, x, y + size * 2.3f, size, COLOR_WHITE, 1.f);
}

static void
draw_guidelines(SDL_Renderer *renderer, const SDL_FRect *rect,
                const struct sc_gamepad_mapper *mapper, float scale) {
    set_color(renderer, COLOR_DARK, 0.35f);
    SDL_RenderFillRect(renderer, rect);

    for (int i = 1; i < SC_GRID_DIVISIONS; ++i) {
        bool middle = 2 * i == SC_GRID_DIVISIONS;
        set_color(renderer, COLOR_WHITE, middle ? 0.45f : 0.18f);
        float x = rect->x + rect->w * i / SC_GRID_DIVISIONS;
        float y = rect->y + rect->h * i / SC_GRID_DIVISIONS;
        SDL_FRect lines[] = {
            {x - scale / 2, rect->y, scale, rect->h},
            {rect->x, y - scale / 2, rect->w, scale},
        };
        SDL_RenderFillRects(renderer, lines, 2);
    }

    if (mapper->has_cursor) {
        set_color(renderer, COLOR_SELECTED, 0.6f);
        float x = rect->x + rect->w * mapper->cursor_x;
        float y = rect->y + rect->h * mapper->cursor_y;
        SDL_FRect lines[] = {
            {x - scale / 2, rect->y, scale, rect->h},
            {rect->x, y - scale / 2, rect->w, scale},
        };
        SDL_RenderFillRects(renderer, lines, 2);
    }
}

static void
draw_categories(SDL_Renderer *renderer, const SDL_FRect *rect,
                const struct sc_gamepad_mapper *mapper,
                struct sc_size content_size, float scale) {
    for (int i = 0; i < SC_GAMEPAD_MAPPER_CATEGORIES; ++i) {
        struct sc_gamepad_mapper_rect r =
            sc_gamepad_mapper_get_category_rect(content_size, i);
        SDL_FRect bg = {
            rect->x + r.x * rect->w, rect->y + r.y * rect->h, r.w * rect->w,
            r.h * rect->h,
        };
        bool current;
        const char *label = sc_gamepad_mapper_get_category(mapper, i, &current);
        SDL_FColor color = current ? COLOR_SELECTED : COLOR_WHITE;
        set_color(renderer, COLOR_DARK, 0.75f);
        SDL_RenderFillRect(renderer, &bg);
        set_color(renderer, color, current ? 1.f : 0.5f);
        SDL_RenderRect(renderer, &bg);
        float size = MIN(10 * scale, bg.w / (strlen(label) + 1));
        draw_text(renderer, label, bg.x + bg.w / 2, bg.y + bg.h / 2, size,
                  color, 1.f);
    }
}

void
sc_gamepad_overlay_render(const struct sc_gamepad_touch *gt,
                          SDL_Renderer *renderer, const SDL_FRect *rect,
                          struct sc_size content_size, float scale) {
    const struct sc_gamepad_mapper *mapper = &gt->mapper;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    const char *notice = sc_gamepad_touch_get_notice(gt);
    if (notice && !mapper->active) {
        draw_banner(renderer, rect, notice, "", false, scale);
    }

    if (mapper->active) {
        draw_guidelines(renderer, rect, mapper, scale);

        char hint[128];
        char keys[128];
        if (gt->naming.active) {
            snprintf(hint, sizeof(hint), "Name of profile %d: %s_", gt->slot,
                     gt->naming.name);
            snprintf(keys, sizeof(keys), "%s", gt->naming.error
                     ? gt->naming.error : "Enter: rename   Esc: cancel");
        } else {
            sc_gamepad_mapper_get_hint(mapper, hint, sizeof(hint));
            if (notice) {
                // Keep the hint, it explains the next step
                snprintf(keys, sizeof(keys), "%s", notice);
            } else {
                char name[41];
                sc_gamepad_touch_get_profile_name(gt, name, sizeof(name));
                snprintf(keys, sizeof(keys),
                         "%d: %s   N: rename   %s+E: save   Esc: discard",
                         gt->slot, name, gt->shortcut_mod_name);
            }
        }
        // Keep the banner away from where the user is working
        bool bottom = mapper->has_cursor && mapper->cursor_y < 0.5f;
        SDL_FRect area = *rect;
        if (!gt->naming.active && sc_gamepad_mapper_has_category_bar(mapper)) {
            draw_categories(renderer, rect, mapper, content_size, scale);
            // Draw the banner above the categories
            area.h *= sc_gamepad_mapper_get_category_rect(content_size, 0).y;
        }
        draw_banner(renderer, &area, hint, keys, bottom, scale);
    }

    // Physical pixels for the shortest side of the content
    float unit = content_size.width < content_size.height ? rect->w : rect->h;
    float radius = unit * SC_GAMEPAD_MARKER_RADIUS;

    for (int i = 0; i < SC_GAMEPAD_CONTROL_COUNT; ++i) {
        if (!mapper->active && !gt->markers_visible) {
            break;
        }

        const struct sc_gamepad_control *control = &gt->profile.controls[i];
        if (control->type == SC_GAMEPAD_CONTROL_TYPE_NONE) {
            continue;
        }

        bool selected = mapper->active && mapper->selected == i;
        bool highlighted = selected || gt->injector.touches[i].pressed;
        float alpha = mapper->active ? 1.f : highlighted ? 0.7f : 0.35f;
        SDL_FColor color = highlighted ? COLOR_SELECTED : COLOR_WHITE;

        float x = rect->x + control->x * rect->w;
        float y = rect->y + control->y * rect->h;
        draw_ring(renderer, x, y, 0, radius, COLOR_DARK, alpha * 0.6f);
        draw_ring(renderer, x, y, radius - 2 * scale, radius, color, alpha);
        draw_text(renderer, labels[i], x, y, radius * 0.55f, color, alpha);

        bool aiming = gt->injector.skill_fan == i;
        if (aiming || (mapper->active
                       && sc_gamepad_control_has_radius(control))) {
            float r = control->radius * unit;
            draw_ring(renderer, x, y, r - 2 * scale, r, color, 0.9f);
        }
        if (aiming) {
            const struct sc_gamepad_injector_touch *touch =
                &gt->injector.touches[i];
            draw_ring(renderer, rect->x + touch->x * rect->w,
                      rect->y + touch->y * rect->h, 0, radius * 0.4f, color,
                      0.9f);
        }
    }

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
}
