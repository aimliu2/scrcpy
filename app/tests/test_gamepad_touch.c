#include "common.h"

#include <assert.h>
#include <math.h>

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
    sc_gamepad_touch_init(&gt, NULL, &screen, speed);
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

    return 0;
}
