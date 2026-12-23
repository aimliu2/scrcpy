# Scrcpy-Smart-Gamepad
Play Android games on your Mac with a game controller. Based on scrcpy.

## Disclaimer

> The game shown in the images and demos is only there to show how the app works. The
game, its name, artwork and characters belong to their respective owners, and are not
covered by the [license](LICENSE). This project is not affiliated with, endorsed by or
sponsored by them, and does not endorse the game.

![Playing an Android game with a controller: the phone and controller connect to a laptop, and both screens show the game](assets/setup.webp)

## Quick start

**[Download the latest release](https://github.com/aimliu2/scrcpy/releases)**

> Remarked : the app was developed and tested on macOS

You need a Laptop(Mac with Apple Silicon), an Android phone, and a controller.
Nothing else has to be installed.

1. On the phone, [enable USB debugging](https://developer.android.com/studio/debug/dev-options#enable),
   then connect the phone and the controller to the Mac.
2. Download and unpack the app. You may download it using Terminal:

   ```bash
   curl -LO https://github.com/aimliu2/scrcpy/releases/download/gamepad-v1.0.0/scrcpy_gamepad_macos_v1.0.0.zip
   unzip scrcpy_gamepad_macos_v1.0.0.zip
   cd scrcpy_gamepad_macos_v1.0.0
   ```

3. Start it, and accept the USB debugging request on the phone the first time:

   ```bash
   ./scrcpy --gamepad=touch --turn-screen-off --max-fps=60 --video-buffer=30
   ```

Always start it from this folder, because the button layouts are saved there in
`gamepad-profiles/`. Next, [place your buttons](#mapper-mode).

> **Remark:** `curl` is optional. You can also download
> `scrcpy_gamepad_macos_v1.0.0.zip` from the
> [release page](https://github.com/aimliu2/scrcpy/releases/tag/gamepad-v1.0.0) with your browser and
> unzip it. macOS then blocks the app, because it is not signed by Apple. To allow it,
> open Terminal in the unpacked folder and run this once, before starting the app:
>
> ```bash
> xattr -dr com.apple.quarantine .
> ```
>
> With `curl`, as in the example above, this is not needed.

## Mapper mode

> Read more details: [mapper guide](doc/smart-gamepad-mapper.md)

Place the controller's buttons and sticks on the game's on-screen controls. Markers
over the game show where each one is.

![Mapper mode opens from the Gamepad menu and shows a marker on each mapped button and stick](assets/mapper.webp)


## Rebuild
> build it from scratch

Required dependencies:

| Tool or library | What it is for | Install |
|---|---|---|
| clang | Compiles the code | `xcode-select --install` |
| [Homebrew](https://brew.sh) | Installs the rest | See its website |
| Meson and Ninja | Set up and run the build | `brew install meson` (includes Ninja) |
| pkg-config | Finds the libraries | `brew install pkg-config` |
| SDL 3 | Window, picture and controller | `brew install sdl3` |
| FFmpeg | Decodes the video and audio | `brew install ffmpeg` |
| libusb | USB (OTG) mode | `brew install libusb` |
| adb | Talks to the phone | `brew install --cask android-platform-tools` |

Then follow the [build guide](doc/smart-gamepad-build.md) to build from scratch, or to
rebuild an existing folder. 

## Limitations
- Some games do not allow controller mapping tools. Check the game's rules before using this.
- **Mac only for now:** there is no Windows or Linux download yet. The Gamepad menu
  and snapshots only exist on macOS.
- **Apple Silicon only:** the download does not run on Intel Macs. Building it from
  source on one may work.

## Tested on

The original scrcpy also supports Windows, Linux and other Android phones, but this fork is only tested on the setup below.

| | |
|---|---|
| **Mac** | MacBook Pro 13-inch (M1, 2020), 8 GB memory |
| **macOS** | Sequoia 15.7.5 |
| **Phone** | Xiaomi 17 Ultra (Snapdragon 8 Elite Gen 5), 16 GB memory |
| **Phone system** | Android 16, HyperOS 3 |
| **Controller** | PS4 controller, over USB |
| **Connection** | Phone and controller wired to the Mac through a USB hub |
| **Libraries** | SDL 3.4.22, FFmpeg libavcodec 63.24 |

## License

This is a modified version of [scrcpy](https://github.com/Genymobile/scrcpy), with
gamepad features added. It is not made or endorsed by the original authors. Both are
under the [Apache License 2.0](LICENSE).

    Copyright (C) 2018 Genymobile
    Copyright (C) 2018-2026 Romain Vimont
    Smart Gamepad changes: Copyright (C) 2026 Aim Liu

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
    See the License for the specific language governing permissions and
    limitations under the License.


