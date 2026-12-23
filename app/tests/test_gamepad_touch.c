#include "common.h"

#include <assert.h>
#include <math.h>

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_iostream.h>

#include "android/input.h"
#include "gamepad_touch.h"
#include "screen.h"

// Stubs, to capture the injected events

static struct sc_control_msg msgs[16];
static unsigned msg_count;

bool
sc_controller_push_msg(struct sc_controller *controller,
                       const struct sc_control_msg *msg) {
    (void) controller;
    assert(msg_count < ARRAY_LEN(msgs));
    msgs[msg_count++] = *msg;
    return true;
}

struct sc_point
sc_screen_convert_content_to_frame_coords(struct sc_screen *screen, int32_t x,
                                          int32_t y) {
    (void) screen;
    return (struct sc_point) {x, y};
}

#define PAD 1
#define DOWN SC_TOUCH_ACTION_DOWN
#define MOVE SC_TOUCH_ACTION_MOVE
#define UP SC_TOUCH_ACTION_UP

static struct sc_screen screen;
static struct sc_gamepad_touch gt;

static void setup(float speed) {
    screen.frame_size = (struct sc_size) {2000, 1000};
    screen.content_size = screen.frame_size;
    bool ok = sc_gamepad_touch_init(&gt, NULL, &screen, speed, NULL);
    assert(ok);
    msg_count = 0;
}

static void touch(int finger, enum sc_touch_action action, float x, float y) {
    sc_gamepad_touch_process_touchpad(&gt, PAD, finger, action, x, y);
}

static void click(bool down) {
    sc_gamepad_touch_process_touchpad_button(&gt, PAD, down);
}

static bool near(float a, float b) {
    return fabsf(a - b) < 0.001f;
}

static void check_msg(unsigned i, enum android_motionevent_action action,
                      int32_t x, int32_t y) {
    assert(i < msg_count);
    assert(msgs[i].type == SC_CONTROL_MSG_TYPE_INJECT_TOUCH_EVENT);
    assert(msgs[i].inject_touch_event.action == action);
    assert(msgs[i].inject_touch_event.pointer_id
            == SC_POINTER_ID_GAMEPAD_POINTER);
    assert(msgs[i].inject_touch_event.position.screen_size.width == 2000);
    assert(abs(msgs[i].inject_touch_event.position.point.x - x) <= 2);
    assert(abs(msgs[i].inject_touch_event.position.point.y - y) <= 2);
}

static void test_move(void) {
    setup(1.f);
    touch(0, DOWN, 0.1f, 0.1f);
    assert(near(gt.x, 0.5f) && near(gt.y, 0.5f)); // landing does not move

    touch(0, MOVE, 0.2f, 0.2f);
    assert(near(gt.x, 0.6f) && near(gt.y, 0.598f)); // same scale on both axes

    // The position is kept on lift, and landing elsewhere does not jump
    touch(0, UP, 0.2f, 0.2f);
    touch(0, DOWN, 0.9f, 0.9f);
    assert(near(gt.x, 0.6f) && near(gt.y, 0.598f));

    // Stay inside the content
    touch(0, MOVE, -9.f, 9.f);
    assert(gt.x == 0.f && gt.y == 1.f);

    assert(!msg_count); // moving never touches the device

    setup(0.5f);
    touch(0, DOWN, 0.1f, 0.5f);
    touch(0, MOVE, 0.3f, 0.5f);
    assert(near(gt.x, 0.6f));
}

static void test_tap(void) {
    setup(1.f);
    touch(0, DOWN, 0.5f, 0.5f);
    click(true);
    touch(0, MOVE, 0.505f, 0.505f); // slip
    click(false);
    assert(msg_count == 2);
    check_msg(0, AMOTION_EVENT_ACTION_DOWN, 1000, 500);
    check_msg(1, AMOTION_EVENT_ACTION_UP, 1000, 500);
    assert(msgs[0].inject_touch_event.pressure == 1.f);
    assert(msgs[1].inject_touch_event.pressure == 0.f);
}

static void test_drag(void) {
    setup(1.f);
    touch(0, DOWN, 0.5f, 0.5f);
    click(true);
    touch(0, MOVE, 0.55f, 0.5f); // starts the drag, without a jump
    touch(0, MOVE, 0.65f, 0.5f);
    click(false);
    assert(msg_count == 3);
    check_msg(0, AMOTION_EVENT_ACTION_DOWN, 1000, 500);
    check_msg(1, AMOTION_EVENT_ACTION_MOVE, 1200, 500);
    check_msg(2, AMOTION_EVENT_ACTION_UP, 1200, 500);
}

static void test_press_before_finger(void) {
    setup(1.f);
    click(true);
    touch(0, DOWN, 0.9f, 0.9f);
    touch(0, MOVE, 0.905f, 0.9f); // slip, relative to where the finger landed
    assert(msg_count == 1);
    click(false);
    check_msg(1, AMOTION_EVENT_ACTION_UP, 1000, 500);
}

static void test_second_finger(void) {
    setup(1.f);
    touch(0, DOWN, 0.5f, 0.5f);
    touch(1, DOWN, 0.1f, 0.1f);
    touch(1, MOVE, 0.4f, 0.4f);
    assert(near(gt.x, 0.5f));

    // It takes over without a jump once the first one is lifted
    touch(0, UP, 0.5f, 0.5f);
    touch(1, MOVE, 0.5f, 0.4f);
    assert(near(gt.x, 0.5f));
    touch(1, MOVE, 0.6f, 0.4f);
    assert(near(gt.x, 0.6f));
}

static void test_release(void) {
    const struct sc_gamepad_processor_ops *ops;
    struct sc_gamepad_device_event evt = {.gamepad_id = PAD};

    setup(1.f);
    ops = gt.gamepad_processor.ops;
    touch(0, DOWN, 0.5f, 0.5f);
    click(true);

    // Another gamepad must not interfere
    sc_gamepad_touch_process_touchpad_button(&gt, PAD + 1, false);
    struct sc_gamepad_device_event other = {.gamepad_id = PAD + 1};
    ops->process_gamepad_removed(&gt.gamepad_processor, &other);
    assert(msg_count == 1);

    // Disconnected while pressed
    ops->process_gamepad_removed(&gt.gamepad_processor, &evt);
    assert(msg_count == 2);
    check_msg(1, AMOTION_EVENT_ACTION_UP, 1000, 500);

    // No second release, and the next gamepad can be used
    sc_gamepad_touch_release(&gt);
    click(false);
    assert(msg_count == 2);
    sc_gamepad_touch_process_touchpad_button(&gt, PAD + 1, true);
    assert(msg_count == 3);
}

static void test_silence(void) {
    setup(1.f);
    touch(0, DOWN, 0.5f, 0.5f);
    click(true);

    // Never reported continuously: unknown, so do not release
    sc_gamepad_touch_check_silence(&gt);
    assert(gt.pressed);

    sc_gamepad_touch_process_report(&gt);
    sc_gamepad_touch_check_silence(&gt);
    assert(gt.pressed);

    gt.last_report -= SC_TICK_FROM_SEC(1);
    sc_gamepad_touch_check_silence(&gt);
    assert(!gt.pressed);
    assert(msg_count == 2);
    check_msg(1, AMOTION_EVENT_ACTION_UP, 1000, 500);
}

static void test_visibility(void) {
    struct sc_gamepad_touch_pointer pointer;

    setup(1.f);
    assert(!sc_gamepad_touch_get_pointer(&gt, &pointer)); // never used

    touch(0, DOWN, 0.5f, 0.5f);
    assert(sc_gamepad_touch_get_pointer(&gt, &pointer));
    assert(!pointer.pressed);

    gt.last_activity -= SC_TICK_FROM_SEC(2);
    assert(!sc_gamepad_touch_get_pointer(&gt, &pointer)); // idle

    click(true);
    gt.last_activity -= SC_TICK_FROM_SEC(2);
    assert(sc_gamepad_touch_get_pointer(&gt, &pointer)); // held
    assert(pointer.pressed);
}

#define CONTROL_ID(ID) (SC_POINTER_ID_GAMEPAD_CONTROL_FIRST + (ID))

static void map(int id, float x, float y) {
    struct sc_gamepad_control *control = &gt.profile.controls[id];
    sc_gamepad_control_init(control, id);
    control->x = x;
    control->y = y;
}

static void button(enum sc_gamepad_button button, bool down) {
    struct sc_gamepad_button_event evt = {
        .gamepad_id = PAD,
        .action = down ? SC_ACTION_DOWN : SC_ACTION_UP,
        .button = button,
    };
    gt.gamepad_processor.ops->process_gamepad_button(&gt.gamepad_processor,
                                                     &evt);
}

static void axis(enum sc_gamepad_axis axis, float value) {
    struct sc_gamepad_axis_event evt = {
        .gamepad_id = PAD,
        .axis = axis,
        .value = value * 32767,
    };
    gt.gamepad_processor.ops->process_gamepad_axis(&gt.gamepad_processor, &evt);
}

static void check_control(unsigned i, int id,
                          enum android_motionevent_action action, int32_t x,
                          int32_t y) {
    assert(i < msg_count);
    assert(msgs[i].inject_touch_event.pointer_id == CONTROL_ID(id));
    assert(msgs[i].inject_touch_event.action == action);
    assert(abs(msgs[i].inject_touch_event.position.point.x - x) <= 2);
    assert(abs(msgs[i].inject_touch_event.position.point.y - y) <= 2);
}

static void test_buttons(void) {
    setup(1.f);
    map(SC_GAMEPAD_BUTTON_SOUTH, 0.8f, 0.7f);
    map(SC_GAMEPAD_CONTROL_R2, 0.9f, 0.5f);

    button(SC_GAMEPAD_BUTTON_EAST, true); // not mapped
    button(SC_GAMEPAD_BUTTON_EAST, false);
    assert(!msg_count);

    // Hold a button while dragging with the touchpad
    button(SC_GAMEPAD_BUTTON_SOUTH, true);
    touch(0, DOWN, 0.5f, 0.5f);
    click(true);
    touch(0, MOVE, 0.55f, 0.5f);
    touch(0, MOVE, 0.65f, 0.5f);
    axis(SC_GAMEPAD_AXIS_RIGHT_TRIGGER, 0.5f);
    axis(SC_GAMEPAD_AXIS_RIGHT_TRIGGER, 0.25f); // still pressed
    assert(msg_count == 4);
    check_control(0, SC_GAMEPAD_BUTTON_SOUTH, AMOTION_EVENT_ACTION_DOWN, 1600,
                  700);
    check_msg(1, AMOTION_EVENT_ACTION_DOWN, 1000, 500);
    check_msg(2, AMOTION_EVENT_ACTION_MOVE, 1200, 500);
    check_control(3, SC_GAMEPAD_CONTROL_R2, AMOTION_EVENT_ACTION_DOWN, 1800,
                  500);
    assert(sc_gamepad_touch_needs_tick(&gt));

    axis(SC_GAMEPAD_AXIS_RIGHT_TRIGGER, 0.f);
    check_control(4, SC_GAMEPAD_CONTROL_R2, AMOTION_EVENT_ACTION_UP, 1800, 500);

    // Everything is released, only once
    sc_gamepad_touch_release(&gt);
    assert(msg_count == 7);
    button(SC_GAMEPAD_BUTTON_SOUTH, false);
    sc_gamepad_touch_release(&gt);
    assert(msg_count == 7);
    assert(!sc_gamepad_touch_needs_tick(&gt));
}

static void test_button_silence(void) {
    setup(1.f);
    map(SC_GAMEPAD_BUTTON_SOUTH, 0.8f, 0.7f);
    button(SC_GAMEPAD_BUTTON_SOUTH, true);
    sc_gamepad_touch_process_report(&gt);
    gt.last_report -= SC_TICK_FROM_SEC(1);
    sc_gamepad_touch_tick(&gt);
    assert(msg_count == 2);
    check_control(1, SC_GAMEPAD_BUTTON_SOUTH, AMOTION_EVENT_ACTION_UP, 1600,
                  700);

    // Disconnected while held
    button(SC_GAMEPAD_BUTTON_SOUTH, true);
    struct sc_gamepad_device_event evt = {.gamepad_id = PAD};
    gt.gamepad_processor.ops->process_gamepad_removed(&gt.gamepad_processor,
                                                      &evt);
    assert(msg_count == 4);
}

static void test_stick(void) {
    const int id = SC_GAMEPAD_CONTROL_LEFT_STICK;
    sc_tick now = SC_TICK_FROM_SEC(1);
    setup(1.f);
    map(id, 0.2f, 0.7f);
    gt.profile.controls[id].radius = 0.1f;

    axis(SC_GAMEPAD_AXIS_LEFTX, 0.1f); // in the dead zone
    sc_gamepad_injector_tick(&gt.injector, now);
    assert(!msg_count);

    // The radius is relative to the shortest side
    axis(SC_GAMEPAD_AXIS_LEFTX, 1.f);
    assert(sc_gamepad_touch_needs_tick(&gt));
    sc_gamepad_injector_tick(&gt.injector, now);
    assert(msg_count == 2);
    check_control(0, id, AMOTION_EVENT_ACTION_DOWN, 400, 700);
    check_control(1, id, AMOTION_EVENT_ACTION_MOVE, 500, 700);

    // No event if it does not move
    sc_gamepad_injector_tick(&gt.injector, now);
    assert(msg_count == 2);

    // Diagonals do not exceed the radius
    axis(SC_GAMEPAD_AXIS_LEFTY, -1.f);
    sc_gamepad_injector_tick(&gt.injector, now);
    check_control(2, id, AMOTION_EVENT_ACTION_MOVE, 471, 629);

    // Released a bit below the dead zone
    axis(SC_GAMEPAD_AXIS_LEFTY, 0.f);
    axis(SC_GAMEPAD_AXIS_LEFTX, 0.1f);
    sc_gamepad_injector_tick(&gt.injector, now);
    assert(msg_count == 4);
    check_control(3, id, AMOTION_EVENT_ACTION_MOVE, 400, 700);
    axis(SC_GAMEPAD_AXIS_LEFTX, 0.05f);
    sc_gamepad_injector_tick(&gt.injector, now);
    assert(msg_count == 5);
    check_control(4, id, AMOTION_EVENT_ACTION_UP, 400, 700);
    assert(!sc_gamepad_touch_needs_tick(&gt));
}

static void test_camera(void) {
    const int id = SC_GAMEPAD_CONTROL_RIGHT_STICK;
    sc_tick now = SC_TICK_FROM_SEC(1);
    setup(1.f);
    map(id, 0.6f, 0.5f);
    gt.profile.controls[id].radius = 0.025f;

    sc_gamepad_injector_tick(&gt.injector, now);
    axis(SC_GAMEPAD_AXIS_RIGHTX, 1.f);
    now += SC_TICK_FROM_MS(10);
    sc_gamepad_injector_tick(&gt.injector, now);
    check_control(0, id, AMOTION_EVENT_ACTION_DOWN, 1200, 500);

    // 1000 pixels per second
    now += SC_TICK_FROM_MS(10);
    sc_gamepad_injector_tick(&gt.injector, now);
    check_control(1, id, AMOTION_EVENT_ACTION_MOVE, 1210, 500);
    now += SC_TICK_FROM_MS(10);
    sc_gamepad_injector_tick(&gt.injector, now);
    check_control(2, id, AMOTION_EVENT_ACTION_MOVE, 1220, 500);

    // Restart from the center at the edge
    now += SC_TICK_FROM_MS(10);
    sc_gamepad_injector_tick(&gt.injector, now);
    assert(msg_count == 5);
    check_control(3, id, AMOTION_EVENT_ACTION_UP, 1220, 500);
    check_control(4, id, AMOTION_EVENT_ACTION_DOWN, 1200, 500);

    axis(SC_GAMEPAD_AXIS_RIGHTX, 0.f);
    sc_gamepad_injector_tick(&gt.injector, now);
    assert(msg_count == 6);
    check_control(5, id, AMOTION_EVENT_ACTION_UP, 1200, 500);
}

static void map_skill_fan(int id, float x, float y) {
    map(id, x, y);
    gt.profile.controls[id].type = SC_GAMEPAD_CONTROL_TYPE_SKILL_FAN;
    gt.profile.controls[id].radius = 0.2f;
}

static void test_skill_fan(void) {
    const int fan = SC_GAMEPAD_CONTROL_L2;
    const int camera = SC_GAMEPAD_CONTROL_RIGHT_STICK;
    const int move = SC_GAMEPAD_CONTROL_LEFT_STICK;
    sc_tick now = SC_TICK_FROM_SEC(1);
    setup(1.f);
    map_skill_fan(fan, 0.8f, 0.5f);
    map_skill_fan(SC_GAMEPAD_CONTROL_R2, 0.7f, 0.5f);
    map(camera, 0.5f, 0.5f);
    map(move, 0.2f, 0.5f);
    gt.profile.controls[move].radius = 0.1f;
    map(SC_GAMEPAD_BUTTON_SOUTH, 0.9f, 0.9f);

    // The camera is released first
    axis(SC_GAMEPAD_AXIS_RIGHTX, 0.5f);
    sc_gamepad_injector_tick(&gt.injector, now);
    axis(SC_GAMEPAD_AXIS_LEFT_TRIGGER, 1.f);
    assert(msg_count == 3);
    check_control(0, camera, AMOTION_EVENT_ACTION_DOWN, 1000, 500);
    check_control(1, camera, AMOTION_EVENT_ACTION_UP, 1000, 500);
    check_control(2, fan, AMOTION_EVENT_ACTION_DOWN, 1600, 500);

    // The touch follows the stick, and its last position is sent on release
    axis(SC_GAMEPAD_AXIS_RIGHTX, 0.f);
    axis(SC_GAMEPAD_AXIS_RIGHTY, 1.f);
    sc_gamepad_injector_tick(&gt.injector, now);
    sc_gamepad_injector_tick(&gt.injector, now);
    assert(msg_count == 4);
    check_control(3, fan, AMOTION_EVENT_ACTION_MOVE, 1600, 700);

    // The other controls still work, but not another skill
    axis(SC_GAMEPAD_AXIS_RIGHT_TRIGGER, 1.f);
    assert(msg_count == 4);
    button(SC_GAMEPAD_BUTTON_SOUTH, true);
    axis(SC_GAMEPAD_AXIS_LEFTX, 1.f);
    sc_gamepad_injector_tick(&gt.injector, now);
    button(SC_GAMEPAD_BUTTON_SOUTH, false);
    axis(SC_GAMEPAD_AXIS_LEFTX, 0.f);
    sc_gamepad_injector_tick(&gt.injector, now);
    assert(msg_count == 9);
    check_control(4, SC_GAMEPAD_BUTTON_SOUTH, AMOTION_EVENT_ACTION_DOWN, 1800,
                  900);
    check_control(6, move, AMOTION_EVENT_ACTION_MOVE, 500, 500);

    axis(SC_GAMEPAD_AXIS_RIGHTY, -1.f);
    axis(SC_GAMEPAD_AXIS_LEFT_TRIGGER, 0.f);
    assert(msg_count == 11);
    check_control(9, fan, AMOTION_EVENT_ACTION_MOVE, 1600, 300);
    check_control(10, fan, AMOTION_EVENT_ACTION_UP, 1600, 300);

    // The ignored skill must be pressed again
    axis(SC_GAMEPAD_AXIS_RIGHT_TRIGGER, 0.9f);
    // The camera waits for the stick to be back at its center
    sc_gamepad_injector_tick(&gt.injector, now);
    assert(msg_count == 11);
    axis(SC_GAMEPAD_AXIS_RIGHTY, 0.f);
    axis(SC_GAMEPAD_AXIS_RIGHTY, 0.5f);
    sc_gamepad_injector_tick(&gt.injector, now);
    assert(msg_count == 12);
    check_control(11, camera, AMOTION_EVENT_ACTION_DOWN, 1000, 500);
}

static void test_skill_fan_cancel(void) {
    const int fan = SC_GAMEPAD_BUTTON_LEFT_SHOULDER;
    sc_tick now = SC_TICK_FROM_SEC(1);
    setup(1.f);
    map_skill_fan(fan, 0.8f, 0.5f); // the camera is not mapped

    // Released at the center
    button(fan, true);
    assert(sc_gamepad_touch_needs_tick(&gt));
    axis(SC_GAMEPAD_AXIS_RIGHTX, -1.f);
    sc_gamepad_injector_tick(&gt.injector, now);
    axis(SC_GAMEPAD_AXIS_RIGHTX, 0.05f);
    button(fan, false);
    assert(msg_count == 4);
    check_control(1, fan, AMOTION_EVENT_ACTION_MOVE, 1400, 500);
    check_control(2, fan, AMOTION_EVENT_ACTION_MOVE, 1600, 500);
    check_control(3, fan, AMOTION_EVENT_ACTION_UP, 1600, 500);
    assert(!sc_gamepad_touch_needs_tick(&gt));

    // Interrupted (the focus is lost for example): canceled, not used
    button(fan, true);
    axis(SC_GAMEPAD_AXIS_RIGHTX, -1.f);
    sc_gamepad_injector_tick(&gt.injector, now);
    sc_gamepad_touch_release(&gt);
    assert(msg_count == 8);
    check_control(6, fan, AMOTION_EVENT_ACTION_MOVE, 1600, 500);
    check_control(7, fan, AMOTION_EVENT_ACTION_UP, 1600, 500);
    button(fan, false);
    assert(msg_count == 8);
    assert(!sc_gamepad_touch_needs_tick(&gt));
}

static void test_start_mapper(void) {
    setup(1.f);
    gt.custom_path = "unused"; // do not create the default directory
    map(SC_GAMEPAD_BUTTON_SOUTH, 0.8f, 0.7f);
    touch(0, DOWN, 0.5f, 0.5f);
    click(true);
    button(SC_GAMEPAD_BUTTON_SOUTH, true);
    assert(msg_count == 2);

    sc_gamepad_touch_start_mapper(&gt);
    assert(msg_count == 4); // released

    // Nothing reaches the device while editing
    click(false);
    click(true);
    touch(0, MOVE, 0.9f, 0.9f);
    button(SC_GAMEPAD_BUTTON_SOUTH, false);
    button(SC_GAMEPAD_BUTTON_SOUTH, true);
    axis(SC_GAMEPAD_AXIS_LEFTX, 1.f);
    sc_gamepad_touch_tick(&gt);
    assert(msg_count == 4);
    assert(gt.mapper.selected == SC_GAMEPAD_CONTROL_LEFT_STICK);
    sc_gamepad_mapper_cancel(&gt.mapper);
    assert(!sc_gamepad_touch_needs_tick(&gt));
}

static void place(enum sc_gamepad_button id, float x, float y) {
    button(id, true);
    sc_gamepad_mapper_mouse_down(&gt.mapper, screen.content_size, x, y);
    sc_gamepad_mapper_mouse_up(&gt.mapper);
}

static void test_select_profile(void) {
    const struct sc_gamepad_control *cross =
        &gt.profile.controls[SC_GAMEPAD_BUTTON_SOUTH];
    char path[1024];

    setup(1.f);
    assert(gt.slot == 1);
    sc_gamepad_touch_start_mapper(&gt);
    place(SC_GAMEPAD_BUTTON_SOUTH, 0.1f, 0.5f);

    // Switching while editing saves the changes, and edits the other one
    assert(sc_gamepad_touch_select_profile(&gt, 2));
    assert(gt.slot == 2);
    assert(gt.mapper.active);
    assert(cross->type == SC_GAMEPAD_CONTROL_TYPE_NONE);
    place(SC_GAMEPAD_BUTTON_SOUTH, 0.2f, 0.5f);
    assert(sc_gamepad_mapper_finish(&gt.mapper));

    // Switching while playing releases the touches
    button(SC_GAMEPAD_BUTTON_SOUTH, true);
    assert(msg_count == 1);
    assert(sc_gamepad_touch_select_profile(&gt, 1));
    assert(msg_count == 2);
    assert(!gt.mapper.active);
    assert(near(cross->x, 0.1f));
    assert(sc_gamepad_touch_get_notice(&gt));
    gt.notice_deadline = 1;
    sc_gamepad_touch_tick(&gt);
    assert(!sc_gamepad_touch_get_notice(&gt));

    // Rename, keeping the changes being edited apart
    char name[41];
    sc_gamepad_touch_start_mapper(&gt);
    place(SC_GAMEPAD_BUTTON_EAST, 0.3f, 0.5f);
    sc_gamepad_touch_start_naming(&gt);
    assert(!*gt.naming.name); // do not propose the default name
    sc_gamepad_touch_naming_append(&gt, " my/ga..me: \xc3\xa9");
    sc_gamepad_touch_naming_erase(&gt);
    assert(sc_gamepad_touch_finish_naming(&gt));
    assert(!strcmp(gt.profile_path, SC_GAMEPAD_PROFILE_DIR "/1_myga..me.json"));
    sc_gamepad_touch_get_profile_name(&gt, name, sizeof(name));
    assert(!strcmp(name, "myga..me"));
    sc_gamepad_mapper_cancel(&gt.mapper);
    assert(gt.profile.controls[SC_GAMEPAD_BUTTON_EAST].type
            == SC_GAMEPAD_CONTROL_TYPE_NONE);

    // The name is kept if it is empty, canceled, or only its case changes
    sc_gamepad_touch_start_mapper(&gt);
    sc_gamepad_touch_start_naming(&gt);
    assert(!strcmp(gt.naming.name, "myga..me"));
    gt.naming.name[0] = '\0';
    assert(sc_gamepad_touch_finish_naming(&gt));
    sc_gamepad_touch_start_naming(&gt);
    sc_gamepad_touch_naming_append(&gt, "x");
    sc_gamepad_touch_cancel_naming(&gt);
    sc_gamepad_touch_get_profile_name(&gt, name, sizeof(name));
    assert(!strcmp(name, "myga..me"));
    strcpy(gt.naming.name, "MYGA");
    gt.naming.active = true;
    assert(sc_gamepad_touch_finish_naming(&gt));

    // Do not overwrite another file
    assert(SDL_SaveFile(SC_GAMEPAD_PROFILE_DIR "/1_other.json", "{", 1));
    sc_gamepad_touch_start_naming(&gt);
    strcpy(gt.naming.name, "other");
    assert(!sc_gamepad_touch_finish_naming(&gt));
    assert(gt.naming.active && gt.naming.error);
    assert(SDL_RemovePath(SC_GAMEPAD_PROFILE_DIR "/1_other.json"));
    sc_gamepad_touch_cancel_naming(&gt);
    sc_gamepad_mapper_cancel(&gt.mapper);

    // Renamed externally
    assert(SDL_RenamePath(SC_GAMEPAD_PROFILE_DIR "/1_MYGA.json",
                          SC_GAMEPAD_PROFILE_DIR "/1_ext.json"));
    sc_gamepad_touch_start_mapper(&gt);
    assert(!strcmp(gt.profile_path, SC_GAMEPAD_PROFILE_DIR "/1_ext.json"));
    sc_gamepad_mapper_cancel(&gt.mapper);

    // Naming an empty profile creates it
    assert(sc_gamepad_touch_select_profile(&gt, 4));
    sc_gamepad_touch_start_mapper(&gt);
    sc_gamepad_touch_start_naming(&gt);
    sc_gamepad_touch_naming_append(&gt, "four");
    assert(sc_gamepad_touch_finish_naming(&gt));
    sc_gamepad_mapper_cancel(&gt.mapper);
    assert(SDL_RemovePath(SC_GAMEPAD_PROFILE_DIR "/4_four.json"));
    assert(sc_gamepad_touch_select_profile(&gt, 1));

    // An invalid profile does not replace the current one
    assert(SDL_SaveFile(SC_GAMEPAD_PROFILE_DIR "/3_bad.json", "{", 1));
    assert(!sc_gamepad_touch_select_profile(&gt, 3));
    assert(gt.slot == 1);
    assert(near(cross->x, 0.1f));

    for (int slot = 1; slot <= 3; ++slot) {
        assert(sc_gamepad_touch_find_profile(&gt, slot, path, sizeof(path)));
        assert(SDL_RemovePath(path));
    }
    assert(SDL_RemovePath(SC_GAMEPAD_PROFILE_DIR));
}

int main(int argc, char *argv[]) {
    (void) argc;
    (void) argv;

    test_move();
    test_tap();
    test_drag();
    test_press_before_finger();
    test_second_finger();
    test_release();
    test_silence();
    test_visibility();
    test_buttons();
    test_button_silence();
    test_stick();
    test_camera();
    test_skill_fan();
    test_skill_fan_cancel();
    test_start_mapper();
    test_select_profile();

    return 0;
}
