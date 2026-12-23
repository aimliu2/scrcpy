#include "gamepad_profile.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_stdinc.h>

#include "util/log.h"

#define SC_GAMEPAD_PROFILE_VERSION 1

static const char *const control_names[] = {
    [SC_GAMEPAD_BUTTON_SOUTH] = "cross",
    [SC_GAMEPAD_BUTTON_EAST] = "circle",
    [SC_GAMEPAD_BUTTON_WEST] = "square",
    [SC_GAMEPAD_BUTTON_NORTH] = "triangle",
    [SC_GAMEPAD_BUTTON_BACK] = "share",
    [SC_GAMEPAD_BUTTON_GUIDE] = "ps",
    [SC_GAMEPAD_BUTTON_START] = "options",
    [SC_GAMEPAD_BUTTON_LEFT_STICK] = "l3",
    [SC_GAMEPAD_BUTTON_RIGHT_STICK] = "r3",
    [SC_GAMEPAD_BUTTON_LEFT_SHOULDER] = "l1",
    [SC_GAMEPAD_BUTTON_RIGHT_SHOULDER] = "r1",
    [SC_GAMEPAD_BUTTON_DPAD_UP] = "dpad_up",
    [SC_GAMEPAD_BUTTON_DPAD_DOWN] = "dpad_down",
    [SC_GAMEPAD_BUTTON_DPAD_LEFT] = "dpad_left",
    [SC_GAMEPAD_BUTTON_DPAD_RIGHT] = "dpad_right",
    [SC_GAMEPAD_CONTROL_L2] = "l2",
    [SC_GAMEPAD_CONTROL_R2] = "r2",
    [SC_GAMEPAD_CONTROL_LEFT_STICK] = "left_stick",
    [SC_GAMEPAD_CONTROL_RIGHT_STICK] = "right_stick",
};

static_assert(ARRAY_LEN(control_names) == SC_GAMEPAD_CONTROL_COUNT,
              "Missing control name");

static const char *const type_names[] = {
    [SC_GAMEPAD_CONTROL_TYPE_NONE] = NULL,
    [SC_GAMEPAD_CONTROL_TYPE_TAP] = "tap",
    [SC_GAMEPAD_CONTROL_TYPE_STICK] = "stick",
    [SC_GAMEPAD_CONTROL_TYPE_CAMERA] = "camera",
    [SC_GAMEPAD_CONTROL_TYPE_SKILL_FAN] = "skill_fan",
};

const char *
sc_gamepad_control_get_name(int id) {
    assert(id >= 0 && id < SC_GAMEPAD_CONTROL_COUNT);
    return control_names[id];
}

void
sc_gamepad_profile_init(struct sc_gamepad_profile *profile) {
    memset(profile, 0, sizeof(*profile));
    strcpy(profile->layout_name, "main");
}

void
sc_gamepad_control_init(struct sc_gamepad_control *control, int id) {
    *control = (struct sc_gamepad_control) {
        .type = id == SC_GAMEPAD_CONTROL_LEFT_STICK
                    ? SC_GAMEPAD_CONTROL_TYPE_STICK
              : id == SC_GAMEPAD_CONTROL_RIGHT_STICK
                    ? SC_GAMEPAD_CONTROL_TYPE_CAMERA
                    : SC_GAMEPAD_CONTROL_TYPE_TAP,
        .radius = id == SC_GAMEPAD_CONTROL_RIGHT_STICK ? 0.25f : 0.12f,
        .dead_zone = 0.12f,
        .sensitivity = 1.f,
    };
}

// Minimal JSON reader, limited to what a profile contains

#define SC_JSON_STRING_MAX 32

struct sc_json_reader {
    const char *start;
    const char *p;
};

typedef bool (*sc_json_member_fn)(struct sc_json_reader *r, const char *key,
                                  void *userdata);

static bool
json_error(struct sc_json_reader *r, const char *msg, const char *detail) {
    unsigned line = 1;
    for (const char *c = r->start; c < r->p; ++c) {
        line += *c == '\n';
    }
    LOGE("Invalid gamepad profile, line %u: %s%s", line, msg, detail);
    return false;
}

static void
json_skip_spaces(struct sc_json_reader *r) {
    while (*r->p == ' ' || *r->p == '\t' || *r->p == '\r' || *r->p == '\n') {
        ++r->p;
    }
}

// Consume the character if it is the next one
static bool
json_accept(struct sc_json_reader *r, char c) {
    json_skip_spaces(r);
    if (*r->p != c) {
        return false;
    }
    ++r->p;
    return true;
}

static bool
json_expect(struct sc_json_reader *r, char c) {
    if (!json_accept(r, c)) {
        char detail[] = {'\'', c, '\'', '\0'};
        return json_error(r, "expected ", detail);
    }
    return true;
}

static bool
json_read_string(struct sc_json_reader *r, char out[SC_JSON_STRING_MAX]) {
    if (!json_expect(r, '"')) {
        return false;
    }
    size_t len = 0;
    while (*r->p != '"') {
        if ((unsigned char) *r->p < ' ') {
            return json_error(r, "unterminated text", "");
        }
        if (*r->p == '\\') {
            return json_error(r, "backslashes are not supported", "");
        }
        if (len == SC_JSON_STRING_MAX - 1) {
            return json_error(r, "text too long", "");
        }
        out[len++] = *r->p++;
    }
    ++r->p;
    out[len] = '\0';
    return true;
}

static bool
json_read_number(struct sc_json_reader *r, float min, float max, float *out) {
    json_skip_spaces(r);
    // strtof() also accepts "nan", "inf" and hexadecimal
    size_t len = strspn(r->p, "0123456789+-.eE");
    char *end;
    float value = strtof(r->p, &end);
    if (!len || end != r->p + len) {
        return json_error(r, "expected a number", "");
    }
    if (!(value >= min && value <= max)) {
        char detail[64];
        snprintf(detail, sizeof(detail), "%g and %g", min, max);
        return json_error(r, "the number must be between ", detail);
    }
    r->p = end;
    *out = value;
    return true;
}

static bool
json_read_object(struct sc_json_reader *r, sc_json_member_fn fn,
                 void *userdata) {
    if (!json_expect(r, '{')) {
        return false;
    }
    if (json_accept(r, '}')) {
        return true;
    }
    do {
        char key[SC_JSON_STRING_MAX];
        if (!json_read_string(r, key) || !json_expect(r, ':')
                || !fn(r, key, userdata)) {
            return false;
        }
    } while (json_accept(r, ','));
    return json_expect(r, '}');
}

struct control_reader {
    struct sc_gamepad_control *control;
    bool has_type;
    bool has_x;
    bool has_y;
    bool has_radius; // radius or dead_zone
    bool is_stick;
};

static bool
read_control_member(struct sc_json_reader *r, const char *key, void *userdata) {
    struct control_reader *cr = userdata;
    struct sc_gamepad_control *control = cr->control;

    if (!strcmp(key, "type")) {
        char type[SC_JSON_STRING_MAX];
        if (!json_read_string(r, type)) {
            return false;
        }
        for (size_t i = 1; i < ARRAY_LEN(type_names); ++i) {
            if (!strcmp(type, type_names[i])) {
                bool stick_type = i == SC_GAMEPAD_CONTROL_TYPE_STICK
                               || i == SC_GAMEPAD_CONTROL_TYPE_CAMERA;
                if (cr->is_stick != stick_type) {
                    return json_error(r, "type not supported by this control: ",
                                      type);
                }
                control->type = i;
                cr->has_type = true;
                return true;
            }
        }
        return json_error(r, "unknown type: ", type);
    }
    if (!strcmp(key, "x")) {
        cr->has_x = true;
        return json_read_number(r, 0.f, 1.f, &control->x);
    }
    if (!strcmp(key, "y")) {
        cr->has_y = true;
        return json_read_number(r, 0.f, 1.f, &control->y);
    }
    if (!strcmp(key, "radius")) {
        cr->has_radius = true;
        return json_read_number(r, SC_GAMEPAD_RADIUS_MIN, SC_GAMEPAD_RADIUS_MAX,
                                &control->radius);
    }
    if (!strcmp(key, "dead_zone")) {
        cr->has_radius = true;
        return json_read_number(r, 0.01f, 0.9f, &control->dead_zone);
    }
    if (cr->is_stick && !strcmp(key, "sensitivity")) {
        return json_read_number(r, 0.1f, 10.f, &control->sensitivity);
    }
    return json_error(r, "unknown setting: ", key);
}

static bool
read_controls_member(struct sc_json_reader *r, const char *key,
                     void *userdata) {
    struct sc_gamepad_profile *profile = userdata;

    int id = 0;
    while (id < SC_GAMEPAD_CONTROL_COUNT && strcmp(key, control_names[id])) {
        ++id;
    }
    if (id == SC_GAMEPAD_CONTROL_COUNT) {
        return json_error(r, "unknown control: ", key);
    }

    struct sc_gamepad_control *control = &profile->controls[id];
    if (control->type != SC_GAMEPAD_CONTROL_TYPE_NONE) {
        return json_error(r, "control defined twice: ", key);
    }

    sc_gamepad_control_init(control, id);
    struct control_reader cr = {
        .control = control,
        .is_stick = sc_gamepad_control_is_stick(id),
    };
    if (!json_read_object(r, read_control_member, &cr)) {
        return false;
    }
    if (!cr.has_type || !cr.has_x || !cr.has_y) {
        return json_error(r, "type, x and y are required for ", key);
    }
    // The type may be defined after the other settings
    if (cr.has_radius && !sc_gamepad_control_has_radius(control)) {
        return json_error(r, "radius and dead_zone are not for a tap: ",
                          key);
    }
    return true;
}

static bool
read_layout_member(struct sc_json_reader *r, const char *key, void *userdata) {
    struct sc_gamepad_profile *profile = userdata;
    if (!strcmp(key, "name")) {
        static_assert(sizeof(profile->layout_name) == SC_JSON_STRING_MAX,
                      "Unexpected layout name size");
        return json_read_string(r, profile->layout_name);
    }
    if (!strcmp(key, "controls")) {
        return json_read_object(r, read_controls_member, profile);
    }
    return json_error(r, "unknown setting: ", key);
}

struct root_reader {
    struct sc_gamepad_profile *profile;
    bool has_version;
    bool has_layout;
};

static bool
read_root_member(struct sc_json_reader *r, const char *key, void *userdata) {
    struct root_reader *rr = userdata;
    if (!strcmp(key, "version")) {
        rr->has_version = true;
        float version;
        return json_read_number(r, SC_GAMEPAD_PROFILE_VERSION,
                                SC_GAMEPAD_PROFILE_VERSION, &version);
    }
    if (!strcmp(key, "layouts")) {
        if (rr->has_layout) {
            return json_error(r, "layouts defined twice", "");
        }
        if (!json_expect(r, '[')
                || !json_read_object(r, read_layout_member, rr->profile)) {
            return false;
        }
        rr->has_layout = true;
        if (json_accept(r, ',')) {
            return json_error(r, "only one layout is supported for now", "");
        }
        return json_expect(r, ']');
    }
    return json_error(r, "unknown setting: ", key);
}

bool
sc_gamepad_profile_parse(struct sc_gamepad_profile *profile, const char *json) {
    sc_gamepad_profile_init(profile);

    struct sc_json_reader r = {
        .start = json,
        .p = json,
    };
    struct root_reader rr = {
        .profile = profile,
    };
    if (!json_read_object(&r, read_root_member, &rr)) {
        return false;
    }
    if (!rr.has_version || !rr.has_layout) {
        return json_error(&r, "version and layouts are required", "");
    }
    json_skip_spaces(&r);
    if (*r.p) {
        return json_error(&r, "unexpected content at the end", "");
    }
    return true;
}

bool
sc_gamepad_profile_serialize(const struct sc_gamepad_profile *profile,
                             struct sc_strbuf *buf) {
    char tmp[256];
    snprintf(tmp, sizeof(tmp),
             "{\n  \"version\": %d,\n  \"layouts\": [\n    {\n"
             "      \"name\": \"%s\",\n      \"controls\": {",
             SC_GAMEPAD_PROFILE_VERSION, profile->layout_name);
    if (!sc_strbuf_append_str(buf, tmp)) {
        return false;
    }

    const char *separator = "\n";
    for (int i = 0; i < SC_GAMEPAD_CONTROL_COUNT; ++i) {
        const struct sc_gamepad_control *c = &profile->controls[i];
        if (c->type == SC_GAMEPAD_CONTROL_TYPE_NONE) {
            continue;
        }

        int len = snprintf(tmp, sizeof(tmp),
                           "%s        \"%s\": { \"type\": \"%s\", "
                           "\"x\": %.4f, \"y\": %.4f",
                           separator, control_names[i], type_names[c->type],
                           c->x, c->y);
        if (sc_gamepad_control_has_radius(c)) {
            len += snprintf(tmp + len, sizeof(tmp) - len,
                            ", \"radius\": %.4f, \"dead_zone\": %.4f",
                            c->radius, c->dead_zone);
        }
        if (sc_gamepad_control_is_stick(i)) {
            snprintf(tmp + len, sizeof(tmp) - len, ", \"sensitivity\": %.4f",
                     c->sensitivity);
        }
        if (!sc_strbuf_append_str(buf, tmp)
                || !sc_strbuf_append_staticstr(buf, " }")) {
            return false;
        }
        separator = ",\n";
    }

    return sc_strbuf_append_staticstr(buf, "\n      }\n    }\n  ]\n}\n");
}

bool
sc_gamepad_profile_find_slot(const char *dir, int slot, char *path,
                             size_t size) {
    assert(slot >= 1 && slot <= SC_GAMEPAD_PROFILE_SLOTS);

    char pattern[16];
    snprintf(pattern, sizeof(pattern), "%d_*.json", slot);
    int count = 0;
    char **names = SDL_GlobDirectory(dir, pattern, 0, &count);
    // names is NULL if the directory does not exist
    const char *name = NULL;
    for (int i = 0; names && i < count; ++i) {
        // The order is unspecified, always select the same one
        if (!name || strcmp(names[i], name) < 0) {
            name = names[i];
        }
    }
    bool found = name;
    if (found) {
        snprintf(path, size, "%s/%s", dir, name);
    } else {
        char date[16] = "new";
        time_t now = time(NULL);
        struct tm *tm = localtime(&now);
        if (tm) {
            strftime(date, sizeof(date), "%Y-%m-%d", tm);
        }
        snprintf(path, size, "%s/%d_%s_profile.json", dir, slot, date);
    }
    SDL_free(names);
    return found;
}

bool
sc_gamepad_profile_load(struct sc_gamepad_profile *profile, const char *path) {
    if (!SDL_GetPathInfo(path, NULL)) {
        LOGI("New gamepad profile: %s", path);
        sc_gamepad_profile_init(profile);
        return true;
    }

    size_t size;
    char *json = SDL_LoadFile(path, &size); // adds a NUL terminator
    if (!json) {
        LOGE("Could not read gamepad profile %s: %s", path, SDL_GetError());
        return false;
    }

    bool ok = sc_gamepad_profile_parse(profile, json);
    SDL_free(json);
    if (!ok) {
        LOGE("Could not load gamepad profile: %s", path);
        return false;
    }

    LOGI("Gamepad profile loaded: %s", path);
    return true;
}

bool
sc_gamepad_profile_save(const struct sc_gamepad_profile *profile,
                        const char *path) {
    struct sc_strbuf buf;
    if (!sc_strbuf_init(&buf, 1024)) {
        return false;
    }

    bool ok = false;
    size_t tmp_path_size = strlen(path) + sizeof(".tmp");
    char *tmp_path = malloc(tmp_path_size);
    if (!tmp_path) {
        LOG_OOM();
        goto end;
    }
    snprintf(tmp_path, tmp_path_size, "%s.tmp", path);

    // Never leave a truncated profile
    ok = sc_gamepad_profile_serialize(profile, &buf)
      && SDL_SaveFile(tmp_path, buf.s, buf.len)
      && SDL_RenamePath(tmp_path, path);
    if (ok) {
        LOGI("Gamepad profile saved: %s", path);
    } else {
        LOGE("Could not save gamepad profile %s: %s", path, SDL_GetError());
    }

    free(tmp_path);
end:
    free(buf.s);
    return ok;
}
