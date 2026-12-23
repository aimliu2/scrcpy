#include "common.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL_filesystem.h>

#include "gamepad_mapper.h"
#include "gamepad_profile.h"

#define L1 SC_GAMEPAD_BUTTON_LEFT_SHOULDER
#define L2 SC_GAMEPAD_CONTROL_L2
#define CROSS SC_GAMEPAD_BUTTON_SOUTH
#define LS SC_GAMEPAD_CONTROL_LEFT_STICK
#define RS SC_GAMEPAD_CONTROL_RIGHT_STICK

static const struct sc_size SIZE = {2000, 1000};

static bool near(float a, float b) {
    return fabsf(a - b) < 0.001f;
}

#define WRAP(CONTROLS) \
    "{\"version\": 1, \"layouts\": [{\"name\": \"main\", \"controls\": {" \
    CONTROLS "}}]}"

static void test_parse(void) {
    struct sc_gamepad_profile p;
    assert(sc_gamepad_profile_parse(&p, WRAP("")));
    assert(sc_gamepad_profile_parse(&p, WRAP(
        "\"cross\": {\"type\": \"tap\", \"x\": 0.25, \"y\": 1},\n"
        "\"right_stick\": {\"type\":\"camera\",\"x\":0.5,\"y\":5e-1,"
        "\"radius\":0.3,\"sensitivity\":2}")));
    assert(p.controls[CROSS].type == SC_GAMEPAD_CONTROL_TYPE_TAP);
    assert(near(p.controls[CROSS].x, 0.25f) && near(p.controls[CROSS].y, 1.f));
    assert(p.controls[RS].type == SC_GAMEPAD_CONTROL_TYPE_CAMERA);
    assert(near(p.controls[RS].sensitivity, 2.f));
    assert(near(p.controls[RS].dead_zone, 0.12f)); // default
    assert(p.controls[L1].type == SC_GAMEPAD_CONTROL_TYPE_NONE);

    // The settings may be in any order
    assert(sc_gamepad_profile_parse(&p, WRAP(
        "\"l2\": {\"radius\": 0.2, \"dead_zone\": 0.3, \"x\": 0.5, \"y\": 0.6,"
        "\"type\": \"skill_fan\"}")));
    assert(p.controls[L2].type == SC_GAMEPAD_CONTROL_TYPE_SKILL_FAN);
    assert(near(p.controls[L2].radius, 0.2f));
    assert(near(p.controls[L2].dead_zone, 0.3f));

    static const char *const invalid[] = {
        WRAP("\"left_stick\": {\"type\": \"skill_fan\", \"x\": 0, \"y\": 0}"),
        WRAP("\"l2\": {\"type\": \"skill_fan\", \"x\": 0, \"y\": 0,"
             "\"sensitivity\": 1}"),
        WRAP("\"cross\": {\"type\": \"tap\", \"x\": 0, \"y\": 0,"
             "\"radius\": 0.1}"),
        WRAP("\"cross\": {\"dead_zone\": 0.1, \"type\": \"tap\","
             "\"x\": 0, \"y\": 0}"),
        "",
        "[]",
        "{}",
        "{\"version\": 1}",
        "{\"version\": 2, \"layouts\": [{}]}",
        "{\"version\": 1, \"layouts\": []}",
        "{\"version\": 1, \"layouts\": [{}, {}]}",
        "{\"version\": 1, \"layouts\": [{}]",
        "{\"version\": 1, \"layouts\": [{}]} x",
        "{\"version\": 1, \"layouts\": [{\"name\": \"main",
        "{\"version\": 1, \"layouts\": [{\"name\": \"a\\\"b\"}]}",
        "{\"version\": 1, \"layouts\": [{\"name\": "
            "\"0123456789012345678901234567890123456789\"}]}",
        WRAP("\"cros\": {\"type\": \"tap\", \"x\": 0, \"y\": 0}"),
        WRAP("\"cross\": {\"type\": \"tap\", \"x\": 0}"),
        WRAP("\"cross\": {\"x\": 0, \"y\": 0}"),
        WRAP("\"cross\": {\"type\": \"tap\", \"x\": 1.1, \"y\": 0}"),
        WRAP("\"cross\": {\"type\": \"tap\", \"x\": nan, \"y\": 0}"),
        WRAP("\"cross\": {\"type\": \"tap\", \"x\": 0x1, \"y\": 0}"),
        WRAP("\"cross\": {\"type\": \"tap\", \"x\": 0, \"y\": 0, \"z\": 0}"),
        WRAP("\"cross\": {\"type\": \"stick\", \"x\": 0, \"y\": 0}"),
        WRAP("\"left_stick\": {\"type\": \"tap\", \"x\": 0, \"y\": 0}"),
        WRAP("\"cross\": {\"type\": \"tap\", \"x\": 0, \"y\": 0},"
             "\"cross\": {\"type\": \"tap\", \"x\": 0, \"y\": 0}"),
    };
    for (size_t i = 0; i < ARRAY_LEN(invalid); ++i) {
        assert(!sc_gamepad_profile_parse(&p, invalid[i]));
    }
}

static void test_round_trip(void) {
    struct sc_gamepad_profile p;
    sc_gamepad_profile_init(&p);
    for (int i = 0; i < SC_GAMEPAD_CONTROL_COUNT; ++i) {
        sc_gamepad_control_init(&p.controls[i], i);
        p.controls[i].x = i / 32.f;
        p.controls[i].y = 1 - i / 32.f;
    }
    p.controls[L2].type = SC_GAMEPAD_CONTROL_TYPE_SKILL_FAN;
    p.controls[L2].radius = 0.3f;

    struct sc_strbuf buf;
    assert(sc_strbuf_init(&buf, 16));
    assert(sc_gamepad_profile_serialize(&p, &buf));
    struct sc_gamepad_profile p2;
    assert(sc_gamepad_profile_parse(&p2, buf.s));
    for (int i = 0; i < SC_GAMEPAD_CONTROL_COUNT; ++i) {
        assert(p.controls[i].type == p2.controls[i].type);
        assert(near(p.controls[i].x, p2.controls[i].x));
        assert(near(p.controls[i].y, p2.controls[i].y));
        assert(near(p.controls[i].radius, p2.controls[i].radius));
    }
    free(buf.s);
}

static struct sc_gamepad_profile profile;
static struct sc_gamepad_mapper mapper;

static void press(enum sc_gamepad_button button) {
    struct sc_gamepad_button_event evt = {
        .action = SC_ACTION_DOWN,
        .button = button,
    };
    sc_gamepad_mapper_process_button(&mapper, &evt);
}

static void push(enum sc_gamepad_axis axis, float value) {
    struct sc_gamepad_axis_event evt = {
        .axis = axis,
        .value = value * 32767,
    };
    sc_gamepad_mapper_process_axis(&mapper, &evt);
}

static void drag(float x1, float y1, float x2, float y2) {
    sc_gamepad_mapper_mouse_move(&mapper, SIZE, x1, y1);
    sc_gamepad_mapper_mouse_down(&mapper, SIZE, x1, y1);
    sc_gamepad_mapper_mouse_move(&mapper, SIZE, x2, y2);
    sc_gamepad_mapper_mouse_up(&mapper);
}

static void start(const char *path) {
    sc_gamepad_profile_init(&profile);
    sc_gamepad_mapper_init(&mapper, &profile, path);
    sc_gamepad_mapper_start(&mapper);
}

static void test_mapper(void) {
    const struct sc_gamepad_control *cross = &profile.controls[CROSS];
    const struct sc_gamepad_control *ls = &profile.controls[LS];

    start("unused");
    drag(0.5f, 0.5f, 0.6f, 0.6f); // nothing selected
    press(CROSS);
    drag(1.2f, 0.5f, 1.2f, 0.5f); // outside
    assert(cross->type == SC_GAMEPAD_CONTROL_TYPE_NONE);
    drag(0.8f, 0.7f, 0.8f, 0.7f);
    assert(cross->type == SC_GAMEPAD_CONTROL_TYPE_TAP);
    assert(near(cross->x, 0.8f) && near(cross->y, 0.7f));

    // A second click elsewhere does not move it
    drag(0.3f, 0.3f, 0.3f, 0.3f);
    assert(near(cross->x, 0.8f));

    // Dragging the marker does, without a jump
    drag(0.81f, 0.7f, 0.71f, 0.6f);
    assert(near(cross->x, 0.7f) && near(cross->y, 0.6f));

    // Place a stick, and keep pushing it meanwhile
    push(SC_GAMEPAD_AXIS_LEFTX, 0.2f);
    assert(mapper.selected == CROSS);
    push(SC_GAMEPAD_AXIS_LEFTX, 1.f);
    assert(mapper.selected == LS);
    drag(0.2f, 0.5f, 0.3f, 0.5f);
    push(SC_GAMEPAD_AXIS_LEFTX, 0.9f);
    assert(!mapper.armed);
    assert(near(ls->x, 0.2f) && near(ls->radius, 0.2f));

    drag(0.2f, 0.7f, 0.2f, 0.9f); // resize
    assert(near(ls->x, 0.2f) && near(ls->radius, 0.4f));
    drag(0.2f, 0.5f, 0.25f, 0.5f); // move
    assert(near(ls->x, 0.25f) && near(ls->radius, 0.4f));

    sc_gamepad_mapper_remove(&mapper, SIZE);
    assert(ls->type == SC_GAMEPAD_CONTROL_TYPE_NONE);

    // Nothing is selected anymore: remove what is under the cursor
    sc_gamepad_mapper_mouse_move(&mapper, SIZE, 0.1f, 0.1f);
    sc_gamepad_mapper_remove(&mapper, SIZE);
    assert(cross->type == SC_GAMEPAD_CONTROL_TYPE_TAP);
    sc_gamepad_mapper_mouse_move(&mapper, SIZE, 0.7f, 0.61f);
    sc_gamepad_mapper_remove(&mapper, SIZE);
    assert(cross->type == SC_GAMEPAD_CONTROL_TYPE_NONE);

    sc_gamepad_mapper_cancel(&mapper);
    assert(cross->type == SC_GAMEPAD_CONTROL_TYPE_NONE);
}

static void test_categories(void) {
    const struct sc_gamepad_control *l2 = &profile.controls[L2];
    const struct sc_gamepad_control *cross = &profile.controls[CROSS];
    const struct sc_gamepad_control *rs = &profile.controls[RS];

    start("unused");
    assert(mapper.category == SC_GAMEPAD_CONTROL_TYPE_TAP);

    sc_gamepad_mapper_select_category(&mapper, 3);
    assert(!mapper.armed);
    push(SC_GAMEPAD_AXIS_LEFT_TRIGGER, 1.f);
    drag(0.5f, 0.5f, 0.6f, 0.5f);
    assert(l2->type == SC_GAMEPAD_CONTROL_TYPE_SKILL_FAN);
    assert(near(l2->x, 0.5f) && near(l2->radius, 0.2f));
    assert(mapper.category == SC_GAMEPAD_CONTROL_TYPE_TAP); // only once

    drag(0.5f, 0.7f, 0.5f, 0.8f); // resize
    assert(near(l2->radius, 0.3f));

    // The category can also be changed after the button is pressed
    press(CROSS);
    sc_gamepad_mapper_select_category(&mapper, 3);
    assert(mapper.armed && mapper.selected == CROSS);
    sc_gamepad_mapper_select_category(&mapper, 2);
    drag(0.2f, 0.2f, 0.3f, 0.2f);
    assert(cross->type == SC_GAMEPAD_CONTROL_TYPE_TAP);
    assert(near(cross->x, 0.3f));

    // Replace a tap with a skill fan, and back
    sc_gamepad_mapper_select_category(&mapper, 3);
    press(CROSS);
    drag(0.2f, 0.2f, 0.2f, 0.2f); // default radius
    assert(cross->type == SC_GAMEPAD_CONTROL_TYPE_SKILL_FAN);
    assert(cross->radius >= SC_GAMEPAD_RADIUS_MIN);
    press(CROSS);
    drag(0.2f, 0.2f, 0.2f, 0.2f);
    assert(cross->type == SC_GAMEPAD_CONTROL_TYPE_TAP);

    // Click on the bar: the camera does not need a push on the stick
    struct sc_gamepad_mapper_rect rect =
        sc_gamepad_mapper_get_category_rect(SIZE, 1);
    float x = rect.x + rect.w / 2;
    float y = rect.y + rect.h / 2;
    drag(x, y, x, y);
    assert(mapper.armed && mapper.selected == RS);
    assert(rs->type == SC_GAMEPAD_CONTROL_TYPE_NONE);
    // The bar is hidden, so a control can be placed there
    assert(!sc_gamepad_mapper_has_category_bar(&mapper));
    drag(x, y, x, y - 0.2f);
    assert(rs->type == SC_GAMEPAD_CONTROL_TYPE_CAMERA);
    assert(near(rs->x, x) && near(rs->y, y) && near(rs->radius, 0.2f));

    // Pressing a button leaves the stick categories
    sc_gamepad_mapper_select_category(&mapper, 0);
    press(L1);
    drag(0.7f, 0.2f, 0.7f, 0.2f);
    assert(profile.controls[L1].type == SC_GAMEPAD_CONTROL_TYPE_TAP);
    assert(profile.controls[LS].type == SC_GAMEPAD_CONTROL_TYPE_NONE);
    sc_gamepad_mapper_cancel(&mapper);
}

static void test_files(void) {
    char path[128];
    char bad_path[160];
    snprintf(path, sizeof(path), "test_gamepad_profile_%p.json",
             (void *) &path);
    snprintf(bad_path, sizeof(bad_path), "missing_dir/%s", path);

    struct sc_gamepad_profile p;
    assert(sc_gamepad_profile_load(&p, path)); // does not exist: empty
    assert(p.controls[CROSS].type == SC_GAMEPAD_CONTROL_TYPE_NONE);

    for (int i = 0; i < 2; ++i) { // create, then replace
        start(path);
        press(CROSS);
        drag(0.4f + i * 0.1f, 0.7f, 0.4f + i * 0.1f, 0.7f);
        assert(sc_gamepad_mapper_finish(&mapper));
        assert(!mapper.active);
        assert(sc_gamepad_profile_load(&p, path));
        assert(near(p.controls[CROSS].x, 0.4f + i * 0.1f));
    }
    assert(SDL_RemovePath(path));

    // On failure, the changes are not lost
    start(bad_path);
    press(CROSS);
    drag(0.4f, 0.7f, 0.4f, 0.7f);
    assert(!sc_gamepad_mapper_finish(&mapper));
    assert(mapper.active);
    assert(profile.controls[CROSS].type == SC_GAMEPAD_CONTROL_TYPE_TAP);
}

static void test_slots(void) {
    char dir[64];
    char path[128];
    char path2[128];
    snprintf(dir, sizeof(dir), "test_gamepad_slots_%p", (void *) &dir);

    // The directory does not exist
    assert(!sc_gamepad_profile_find_slot(dir, 2, path, sizeof(path)));
    size_t len = strlen(dir);
    assert(!strncmp(path + len, "/2_20", 5));
    assert(!strcmp(path + len + 13, "_profile.json"));

    assert(SDL_CreateDirectory(dir));
    sc_gamepad_profile_init(&profile);
    assert(sc_gamepad_profile_save(&profile, path));
    assert(sc_gamepad_profile_find_slot(dir, 2, path2, sizeof(path2)));
    assert(!strcmp(path, path2));
    assert(!sc_gamepad_profile_find_slot(dir, 1, path2, sizeof(path2)));

    // It may be renamed, as long as the number is kept
    snprintf(path2, sizeof(path2), "%s/2_my game.json", dir);
    assert(SDL_RenamePath(path, path2));
    assert(sc_gamepad_profile_find_slot(dir, 2, path, sizeof(path)));
    assert(!strcmp(path, path2));

    assert(SDL_RemovePath(path));
    assert(SDL_RemovePath(dir));
}

int main(int argc, char *argv[]) {
    (void) argc;
    (void) argv;

    test_parse();
    test_round_trip();
    test_mapper();
    test_categories();
    test_files();
    test_slots();

    return 0;
}
