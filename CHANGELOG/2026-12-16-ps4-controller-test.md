# 2026-12-16: PS4 controller test on Mac

**Result:** the PS4 controller works on the Mac over Bluetooth, trackpad
included. SDL can read everything, including two fingers, once its motion sensors
are turned on.

**Setup:** DualShock 4 over Bluetooth, macOS on ARM, SDL 3.4.22. No phone or
scrcpy involved. Test programs are in [`gamepad-test/`](../gamepad-test/README.md).

## Results

| Test | Program | Result |
|---|---|---|
| Buttons, sticks, triggers | `gamepad_test` (SDL) | Pass |
| Trackpad click | `gamepad_test` (SDL) | Pass |
| Trackpad movement, first run | `gamepad_test` (SDL) | **Fail:** 0 moves |
| Trackpad movement, retest | `gamepad_test` (SDL) | Pass, reported by hand; controller probably not restarted first |
| Trackpad movement, Bluetooth and controller restarted | `gamepad_test` (SDL) | **Fail**, reported by hand; battery level not recorded |
| Everything, sensors on, 2.2 min | `gamepad_test --sensors` (SDL) | **Pass:** 107 button presses, 1374 trackpad moves, 9 clicks, two fingers, longest silence 0.5 s |
| Trackpad movement and click | `touchpad_raw` (direct) | Pass: 72 moves, 2 clicks |
| Trackpad as a pointer | `pointer_test` (direct) | Pass, confirmed by hand |

## Findings

- The controller starts in a basic Bluetooth format without finger positions.
  Reading its calibration data switches it to the full format, which arrived
  about 57 times a second.
- On this Mac, SDL does not appear to switch the format by itself. Turning on the
  motion sensors makes it read the calibration data, and trackpad movement works.
- An early run got no input at all, even without SDL. A later attempt worked;
  the cause was not confirmed.
- The controller went silent after SDL opened it, and SDL was first blamed.
  **This is not settled:** the battery was later found to be empty and its level
  was not checked during the tests.
- Connection drops about 5 seconds after reconnecting were probably also caused
  by the battery.

## Decisions

- The pointer moves relative to the finger, starting from the middle of the
  screen.
- Speed is the only pointer setting.
- Use SDL with the motion sensors on to read the controller. The direct reader
  stays as a fallback.

## Still to test, with a charged controller

- [ ] 10 minutes with `gamepad_test --sensors` without freezing
- [ ] Reconnecting after turning the controller off and on
- [ ] Preferred pointer speed
- [ ] Controlling the phone and game through scrcpy
