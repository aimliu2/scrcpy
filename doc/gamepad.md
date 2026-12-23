# Gamepad

Several gamepad input modes are available:

 - `--gamepad=disabled` (default)
 - `--gamepad=uhid` (or `-G`): simulates physical HID gamepads using the UHID
   kernel module on the device
 - `--gamepad=aoa`: simulates physical HID gamepads using the AOAv2 protocol
 - `--gamepad=touch`: converts gamepad inputs to touch events (only in this fork)


## Physical gamepad simulation

Two modes allow to simulate physical HID gamepads on the device, one for each
physical gamepad plugged into the computer.


### UHID

This mode simulates physical HID gamepads using the [UHID] kernel module on the
device.

[UHID]: https://kernel.org/doc/Documentation/hid/uhid.txt

To enable UHID gamepads, use:

```bash
scrcpy --gamepad=uhid
scrcpy -G  # short version
```

Note: UHID may not work on old Android versions due to permission errors.


### AOA

This mode simulates physical HID gamepads using the [AOAv2] protocol.

[AOAv2]: https://source.android.com/devices/accessories/aoa2#hid-support

To enable AOA gamepads, use:

```bash
scrcpy --gamepad=aoa
```

Contrary to the other mode, it works at the USB level directly (so it only works
over USB).

It does not use the scrcpy server, and does not require `adb` (USB debugging).
Therefore, it is possible to control the device (but not mirror) even with USB
debugging disabled (see [OTG](otg.md)).

Note: For some reason, in this mode, Android detects multiple physical gamepads
as a single misbehaving one. Use UHID if you need multiple gamepads.

Note: On Windows, it may only work in [OTG mode](otg.md), not while mirroring
(it is not possible to open a USB device if it is already open by another
process like the _adb daemon_).


## Touch

This mode sends touch events, for games which do not support gamepads. It is
specific to this fork, and tested only with a PS4 controller on macOS.

```bash
scrcpy --gamepad=touch
scrcpy --gamepad=touch --gamepad-pointer-speed=2  # from 0.1 to 10, default 1.5
```

The touchpad works without any configuration:

 - slide a finger to move the pointer, without touching the device
 - press the touchpad to tap
 - press, hold and slide to drag

The pointer is drawn only in the scrcpy window (it is not recorded), and hides
after 2 seconds. The gamepad only works while the window has the focus (click
on it if nothing happens).

To use the buttons and sticks, [map them](smart-gamepad-mapper.md) to positions
on the screen. Four profiles are available, or you can choose a file:

```bash
scrcpy --gamepad=touch --gamepad-profile=mygame.json
```

Every touch is released if the window loses the focus, or if the gamepad
disconnects or stops responding for 1 second. A warning is printed whenever the
gamepad sends nothing for half a second.
