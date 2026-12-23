# Smart gamepad: launch options

Run from the repo folder, with the controller connected to the Mac:

```bash
./run x --gamepad=touch --gamepad-pointer-speed=2 --turn-screen-off --max-fps=60 --video-buffer=30
```


## Added by this fork

| Option | Values | Default | What it does |
|---|---|---|---|
| `--gamepad=touch` | | off | Turns controller input into touches |
| `--gamepad-pointer-speed=N` | 0.1 to 10 | 1.5 | Trackpad pointer speed. Higher is faster |
| `--gamepad-profile=FILE` | a `.json` file | profile 1 | Uses this file in place of profile 1. [Profiles and mapping](smart-gamepad-mapper.md) |

At speed 1, sliding across the whole trackpad moves the pointer by the length of
the picture's longest side. At 2, half a slide is enough.

The speed is set at launch, so restart scrcpy to change it.

## Useful scrcpy options

| Option | What it does |
|---|---|
| `--turn-screen-off` | Turns the phone's screen off while you play |
| `--max-fps=60` | Limits the video to 60 frames per second |
| `--video-buffer=30` | Smoother video, but shown 30 ms later. Doesn't delay touches |
| `--max-size=1600` | Smaller picture. Try it if the video stutters |
| `--print-fps` | Prints the frame rate in the terminal |
| `--fullscreen` | Starts in fullscreen |

More about this mode: [gamepad.md](gamepad.md#touch).
Every option: `./run x --help`.
