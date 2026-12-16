# Gamepad test

Tests a PS4 controller on a Mac over Bluetooth, before adding it to scrcpy. No
phone is needed.

| Program | Use it for |
|---|---|
| **`gamepad_test --sensors`** | **Main test:** reads everything through SDL, as the plugin will |
| `pointer_test` | Trying the touchpad pointer and its speed |
| `battery` | Checking the battery level before a test |
| `touchpad_raw` | Printing raw finger positions |

Run only one at a time. Run all commands from the scrcpy folder.

## Connect the controller

**Normally:** press **PS** once and wait a few seconds. Don't hold Share.

**Pair it only the first time, or after using it with another device:**

1. In **System Settings > Bluetooth**, forget **DUALSHOCK 4 Wireless
   Controller** if it is listed.
2. Turn off Bluetooth on any phone or PS4 the controller was used with.
3. With the controller off, hold **Share + PS** until the light flashes quickly.
4. Connect it in Bluetooth settings.

To turn the controller off, hold **PS** for 10 seconds.

## Check the battery

```bash
./gamepad-test/battery
```

It prints the level in steps of about 10% and exits. Charge the controller
before testing if it is at 25% or less.

This switches the controller to its full format, so turn it off and on again
before running `gamepad_test`.

## Run the pointer test

```bash
./gamepad-test/pointer_test
```

| Control | Action |
|---|---|
| Slide a finger | Move the pointer, starting from the middle |
| Press the pad | Tap (squares change color when hit) |
| Press, hold and slide | Drag (draws a line) |
| D-pad up / down | Pointer speed |
| C key | Center the pointer |
| Esc key | Quit and print the summary |

### Check

- [ ] The smallest square can be hit. Best speed: ____
- [ ] Every button shows up next to `held:`
- [ ] Both sticks move in the boxes at the bottom right
- [ ] Buttons and sticks still work while sliding on the pad
- [ ] No `FROZEN` message in 10 minutes
- [ ] It recovers after turning the controller off, then pressing PS

## Troubleshooting

- **"No controller":** press PS. If the light goes out again, pair it again.
- **"Not responding" or "FROZEN":** the connection is stuck. Turn the controller
  off, then press PS. Pair again only if that fails.
- **Connects, then drops after a few seconds:** charge it, turn off Bluetooth on
  other devices it was used with, then pair it again.
- **Still no input:** allow your terminal app in **System Settings > Privacy &
  Security > Input Monitoring**, then quit and reopen it.

## What we found

- Over Bluetooth the controller starts in a basic format without finger
  positions. Reading its calibration data switches it to the full format.
- SDL normally switches it by sending a command, which did not work on this Mac.
  Turning on the motion sensors makes SDL read the calibration data, and then the
  touchpad works.
- An early freeze was blamed on SDL, but the battery was low at the time.
- `ds4.c` reads the controller directly, without SDL. It is kept as a fallback.
- The full format arrived about 57 times a second.

## Rebuild

Needed only after changing the code. Requires `brew install sdl3 pkg-config`.

```bash
cd gamepad-test
cc -Wall -Wextra -O2 pointer_test.c ds4.c -o pointer_test $(pkg-config --cflags --libs sdl3) -framework IOKit -framework CoreFoundation
cc -Wall -Wextra -O2 battery.c ds4.c -o battery -framework IOKit -framework CoreFoundation
cc -Wall -Wextra touchpad_raw.c -o touchpad_raw -framework IOKit -framework CoreFoundation
cc -Wall -Wextra gamepad_test.c -o gamepad_test $(pkg-config --cflags --libs sdl3)
```
