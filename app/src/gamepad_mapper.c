#include "gamepad_mapper.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

// Tolerance to grab the circle of a stick
#define SC_RING_TOLERANCE 0.02f

#define SC_AXIS_PUSH_LEVEL 0.6f
#define SC_AXIS_RELEASE_LEVEL 0.4f

// Relative to the shortest side of the content
#define SC_CATEGORY_WIDTH 0.24f
#define SC_CATEGORY_HEIGHT 0.06f

static const struct {
    enum sc_gamepad_control_type type;
    const char *label;
} categories[] = {
    {SC_GAMEPAD_CONTROL_TYPE_STICK, "1 Move"},
    {SC_GAMEPAD_CONTROL_TYPE_CAMERA, "2 Camera/pan"},
    {SC_GAMEPAD_CONTROL_TYPE_TAP, "3 Tap/hold"},
    {SC_GAMEPAD_CONTROL_TYPE_SKILL_FAN, "4 Skill Fan"},
};

static_assert(ARRAY_LEN(categories) == SC_GAMEPAD_MAPPER_CATEGORIES,
              "Missing category");

void
sc_gamepad_mapper_init(struct sc_gamepad_mapper *mapper,
                       struct sc_gamepad_profile *profile, const char *path) {
    memset(mapper, 0, sizeof(*mapper));
    mapper->profile = profile;
    mapper->path = path;
    mapper->selected = -1;
    mapper->category = SC_GAMEPAD_CONTROL_TYPE_TAP;
}

void
sc_gamepad_mapper_start(struct sc_gamepad_mapper *mapper) {
    assert(!mapper->active);
    assert(mapper->path);
    sc_gamepad_mapper_init(mapper, mapper->profile, mapper->path);
    mapper->backup = *mapper->profile;
    mapper->active = true;
}

bool
sc_gamepad_mapper_finish(struct sc_gamepad_mapper *mapper) {
    assert(mapper->active);
    mapper->drag = SC_GAMEPAD_MAPPER_DRAG_NONE;
    if (memcmp(mapper->profile, &mapper->backup, sizeof(mapper->backup))
            && !sc_gamepad_profile_save(mapper->profile, mapper->path)) {
        mapper->save_failed = true;
        return false;
    }
    mapper->active = false;
    return true;
}

void
sc_gamepad_mapper_cancel(struct sc_gamepad_mapper *mapper) {
    assert(mapper->active);
    *mapper->profile = mapper->backup;
    mapper->active = false;
}

static void
sc_gamepad_mapper_arm(struct sc_gamepad_mapper *mapper, int id) {
    if (mapper->drag != SC_GAMEPAD_MAPPER_DRAG_NONE) {
        return;
    }
    mapper->selected = id;
    mapper->armed = true;
    mapper->save_failed = false;
    if (id == SC_GAMEPAD_CONTROL_LEFT_STICK) {
        mapper->category = SC_GAMEPAD_CONTROL_TYPE_STICK;
    } else if (id == SC_GAMEPAD_CONTROL_RIGHT_STICK) {
        mapper->category = SC_GAMEPAD_CONTROL_TYPE_CAMERA;
    } else if (mapper->category != SC_GAMEPAD_CONTROL_TYPE_SKILL_FAN) {
        mapper->category = SC_GAMEPAD_CONTROL_TYPE_TAP;
    }
}

void
sc_gamepad_mapper_select_category(struct sc_gamepad_mapper *mapper, int index) {
    assert(index >= 0 && index < SC_GAMEPAD_MAPPER_CATEGORIES);
    if (mapper->drag != SC_GAMEPAD_MAPPER_DRAG_NONE) {
        return;
    }

    enum sc_gamepad_control_type type = categories[index].type;
    if (type == SC_GAMEPAD_CONTROL_TYPE_STICK) {
        sc_gamepad_mapper_arm(mapper, SC_GAMEPAD_CONTROL_LEFT_STICK);
        return;
    }
    if (type == SC_GAMEPAD_CONTROL_TYPE_CAMERA) {
        sc_gamepad_mapper_arm(mapper, SC_GAMEPAD_CONTROL_RIGHT_STICK);
        return;
    }

    mapper->category = type;
    mapper->save_failed = false;
    if (!mapper->armed || sc_gamepad_control_is_stick(mapper->selected)) {
        // Wait for a button
        mapper->selected = -1;
        mapper->armed = false;
    }
}

bool
sc_gamepad_mapper_has_category_bar(const struct sc_gamepad_mapper *mapper) {
    return !mapper->armed && mapper->drag == SC_GAMEPAD_MAPPER_DRAG_NONE;
}

struct sc_gamepad_mapper_rect
sc_gamepad_mapper_get_category_rect(struct sc_size content_size, int index) {
    float unit = MIN(content_size.width, content_size.height);
    float w = SC_CATEGORY_WIDTH * unit / content_size.width;
    float h = SC_CATEGORY_HEIGHT * unit / content_size.height;
    return (struct sc_gamepad_mapper_rect) {
        .x = 0.5f + (index - SC_GAMEPAD_MAPPER_CATEGORIES / 2.f) * w,
        .y = 1.f - h,
        .w = w,
        .h = h,
    };
}

const char *
sc_gamepad_mapper_get_category(const struct sc_gamepad_mapper *mapper,
                               int index, bool *current) {
    assert(index >= 0 && index < SC_GAMEPAD_MAPPER_CATEGORIES);
    *current = categories[index].type == mapper->category;
    return categories[index].label;
}

// Return false if the click is not on the category bar
static bool
sc_gamepad_mapper_click_category(struct sc_gamepad_mapper *mapper,
                                 struct sc_size content_size, float x,
                                 float y) {
    if (!sc_gamepad_mapper_has_category_bar(mapper)) {
        return false;
    }
    for (int i = 0; i < SC_GAMEPAD_MAPPER_CATEGORIES; ++i) {
        struct sc_gamepad_mapper_rect rect =
            sc_gamepad_mapper_get_category_rect(content_size, i);
        if (x >= rect.x && x < rect.x + rect.w && y >= rect.y) {
            sc_gamepad_mapper_select_category(mapper, i);
            return true;
        }
    }
    return false;
}

void
sc_gamepad_mapper_process_button(struct sc_gamepad_mapper *mapper,
                                 const struct sc_gamepad_button_event *event) {
    if (event->action == SC_ACTION_DOWN) {
        sc_gamepad_mapper_arm(mapper, event->button);
    }
}

void
sc_gamepad_mapper_process_axis(struct sc_gamepad_mapper *mapper,
                               const struct sc_gamepad_axis_event *event) {
    float level = fabsf(event->value / 32767.f);
    bool *pushed = &mapper->axis_pushed[event->axis];
    if (level <= SC_AXIS_RELEASE_LEVEL) {
        *pushed = false;
    } else if (level >= SC_AXIS_PUSH_LEVEL && !*pushed) {
        *pushed = true;
        static const int ids[] = {
            [SC_GAMEPAD_AXIS_LEFTX] = SC_GAMEPAD_CONTROL_LEFT_STICK,
            [SC_GAMEPAD_AXIS_LEFTY] = SC_GAMEPAD_CONTROL_LEFT_STICK,
            [SC_GAMEPAD_AXIS_RIGHTX] = SC_GAMEPAD_CONTROL_RIGHT_STICK,
            [SC_GAMEPAD_AXIS_RIGHTY] = SC_GAMEPAD_CONTROL_RIGHT_STICK,
            [SC_GAMEPAD_AXIS_LEFT_TRIGGER] = SC_GAMEPAD_CONTROL_L2,
            [SC_GAMEPAD_AXIS_RIGHT_TRIGGER] = SC_GAMEPAD_CONTROL_R2,
        };
        sc_gamepad_mapper_arm(mapper, ids[event->axis]);
    }
}

// Distance relative to the shortest side of the content
static float
get_distance(struct sc_size content_size, float x1, float y1, float x2,
             float y2) {
    float dx = (x2 - x1) * content_size.width;
    float dy = (y2 - y1) * content_size.height;
    return sqrtf(dx * dx + dy * dy)
         / MIN(content_size.width, content_size.height);
}

// Return the control whose marker is at this position, -1 if none
static int
sc_gamepad_mapper_find_marker(const struct sc_gamepad_mapper *mapper,
                              struct sc_size content_size, float x, float y) {
    int id = -1;
    float best = SC_GAMEPAD_MARKER_RADIUS;
    for (int i = 0; i < SC_GAMEPAD_CONTROL_COUNT; ++i) {
        const struct sc_gamepad_control *c = &mapper->profile->controls[i];
        if (c->type == SC_GAMEPAD_CONTROL_TYPE_NONE) {
            continue;
        }
        float dist = get_distance(content_size, x, y, c->x, c->y);
        if (dist <= best) {
            best = dist;
            id = i;
        }
    }
    return id;
}

static void
sc_gamepad_mapper_grab(struct sc_gamepad_mapper *mapper,
                       struct sc_size content_size, float x, float y) {
    mapper->selected =
        sc_gamepad_mapper_find_marker(mapper, content_size, x, y);
    if (mapper->selected != -1) {
        const struct sc_gamepad_control *c =
            &mapper->profile->controls[mapper->selected];
        mapper->drag = SC_GAMEPAD_MAPPER_DRAG_MOVE;
        mapper->grab_x = c->x - x;
        mapper->grab_y = c->y - y;
        return;
    }

    for (int i = 0; i < SC_GAMEPAD_CONTROL_COUNT; ++i) {
        const struct sc_gamepad_control *c = &mapper->profile->controls[i];
        if (!sc_gamepad_control_has_radius(c)) {
            continue;
        }
        float dist = get_distance(content_size, x, y, c->x, c->y);
        if (fabsf(dist - c->radius) <= SC_RING_TOLERANCE) {
            mapper->selected = i;
            mapper->drag = SC_GAMEPAD_MAPPER_DRAG_RESIZE;
            return;
        }
    }
}

void
sc_gamepad_mapper_mouse_down(struct sc_gamepad_mapper *mapper,
                             struct sc_size content_size, float x, float y) {
    if (x < 0.f || x > 1.f || y < 0.f || y > 1.f) {
        // Outside the content
        return;
    }

    mapper->save_failed = false;

    if (sc_gamepad_mapper_click_category(mapper, content_size, x, y)) {
        return;
    }

    if (!mapper->armed) {
        sc_gamepad_mapper_grab(mapper, content_size, x, y);
        return;
    }

    mapper->armed = false;
    int id = mapper->selected;
    struct sc_gamepad_control *control = &mapper->profile->controls[id];
    bool stick = sc_gamepad_control_is_stick(id);
    if (control->type == SC_GAMEPAD_CONTROL_TYPE_NONE
            || (!stick && control->type != mapper->category)) {
        sc_gamepad_control_init(control, id);
        if (!stick) {
            control->type = mapper->category;
        }
    }
    mapper->category = SC_GAMEPAD_CONTROL_TYPE_TAP;
    control->x = x;
    control->y = y;
    mapper->grab_x = 0.f;
    mapper->grab_y = 0.f;
    mapper->drag = sc_gamepad_control_has_radius(control)
                  ? SC_GAMEPAD_MAPPER_DRAG_RESIZE
                  : SC_GAMEPAD_MAPPER_DRAG_MOVE;
}

void
sc_gamepad_mapper_mouse_move(struct sc_gamepad_mapper *mapper,
                             struct sc_size content_size, float x, float y) {
    mapper->has_cursor = x >= 0.f && x <= 1.f && y >= 0.f && y <= 1.f;
    mapper->cursor_x = x;
    mapper->cursor_y = y;

    if (mapper->drag == SC_GAMEPAD_MAPPER_DRAG_NONE) {
        return;
    }

    struct sc_gamepad_control *control =
        &mapper->profile->controls[mapper->selected];
    if (mapper->drag == SC_GAMEPAD_MAPPER_DRAG_MOVE) {
        control->x = CLAMP(x + mapper->grab_x, 0.f, 1.f);
        control->y = CLAMP(y + mapper->grab_y, 0.f, 1.f);
    } else {
        float dist = get_distance(content_size, x, y, control->x, control->y);
        // A simple click keeps the current size
        if (dist >= SC_GAMEPAD_RADIUS_MIN) {
            control->radius = MIN(dist, SC_GAMEPAD_RADIUS_MAX);
        }
    }
}

void
sc_gamepad_mapper_mouse_up(struct sc_gamepad_mapper *mapper) {
    mapper->drag = SC_GAMEPAD_MAPPER_DRAG_NONE;
}

void
sc_gamepad_mapper_remove(struct sc_gamepad_mapper *mapper,
                         struct sc_size content_size) {
    if (mapper->selected == -1 && mapper->has_cursor) {
        mapper->selected =
            sc_gamepad_mapper_find_marker(mapper, content_size,
                                          mapper->cursor_x,
                                          mapper->cursor_y);
    }
    if (mapper->selected == -1) {
        return;
    }
    memset(&mapper->profile->controls[mapper->selected], 0,
           sizeof(struct sc_gamepad_control));
    mapper->selected = -1;
    mapper->armed = false;
    mapper->drag = SC_GAMEPAD_MAPPER_DRAG_NONE;
}

void
sc_gamepad_mapper_get_hint(const struct sc_gamepad_mapper *mapper,
                           char *buf, size_t size) {
    if (mapper->save_failed) {
        snprintf(buf, size, "COULD NOT SAVE, see the terminal");
        return;
    }
    bool fan = mapper->category == SC_GAMEPAD_CONTROL_TYPE_SKILL_FAN;
    if (mapper->selected == -1 && fan) {
        snprintf(buf, size, "Skill Fan (release to cancel): press a controller "
                            "button");
        return;
    }
    if (mapper->selected == -1) {
        snprintf(buf, size, "Press a controller button or push a stick. "
                            "Delete removes a marker");
        return;
    }

    const char *name = sc_gamepad_control_get_name(mapper->selected);
    bool stick = sc_gamepad_control_is_stick(mapper->selected);
    const struct sc_gamepad_control *control =
        &mapper->profile->controls[mapper->selected];
    bool mapped = control->type != SC_GAMEPAD_CONTROL_TYPE_NONE;
    const char *remove = mapped ? ", or Delete to remove" : "";
    if (!mapper->armed) {
        snprintf(buf, size, "%s: drag to move%s, Delete to remove", name,
                 sc_gamepad_control_has_radius(control)
                    ? ", drag the circle to resize" : "");
    } else if (stick) {
        snprintf(buf, size, "%s: press on its center, drag to its edge%s",
                 name, remove);
    } else if (fan) {
        snprintf(buf, size, "%s: press on the skill, drag to the middle of its "
                            "areas%s", name, remove);
    } else {
        snprintf(buf, size, "%s: click where it must touch%s", name, remove);
    }
}
