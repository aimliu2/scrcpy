# Building this fork on macOS (Apple Silicon)

Short notes for the `smart-gamepad` branch. The full upstream guide is
[build.md](build.md).

[Meson](https://mesonbuild.com) sets up a build folder, and Ninja compiles the
code in it. We only change the Mac app, so the phone-side server is reused as is
and neither Java nor the Android SDK is needed.

## Build from scratch

Install the tools and libraries. Homebrew's `scrcpy` is not needed. `meson` also
installs Ninja.

```bash
xcode-select --install   # Apple clang, only if it is missing
brew install meson pkg-config sdl3 ffmpeg libusb
brew install --cask android-platform-tools   # only if adb is missing
```

Get this fork. The original scrcpy repo has no gamepad features.

```bash
git clone -b smart-gamepad https://github.com/aimliu2/scrcpy.git scrcpy-smartgamepad
cd scrcpy-smartgamepad
```

Download the ready-made server file and check it:

```bash
curl -L -o scrcpy-server https://github.com/Genymobile/scrcpy/releases/download/v5.1/scrcpy-server-v5.1
shasum -a 256 scrcpy-server
# 5.1: 7adb82c9634e015df3b34d7eef44a2a0fde4cd2a5d302a886e438e47f15c1739
```

The server and this fork must be the same version. To build the server from
source instead, see [build.md](build.md).

Then build:

```bash
meson setup x --buildtype=release --strip -Db_lto=true -Dprebuilt_server="$PWD/scrcpy-server"
ninja -Cx
```

## Run

```bash
./run x --gamepad=touch --turn-screen-off --max-fps=60 --video-buffer=30
```

`scrcpy` still runs the Homebrew version, which is useful for comparing.

## After changing the code

```bash
ninja -Cx
```

## Rebuild an existing folder

Use this if `x` stops opening after a `brew upgrade` ("Library not loaded"), or
if the project folder was moved or renamed. It clears `x/` and finds the
libraries again. The code and game profiles are not affected.

```bash
meson setup --wipe x
ninja -Cx
```

## Debug build and tests

Slower, with memory checks. Use it to find bugs, not to play.

```bash
meson setup build-debug --buildtype=debug -Db_sanitize=address,undefined -Dprebuilt_server="$PWD/scrcpy-server"
ninja -Cbuild-debug
meson test -C build-debug
./run build-debug
```

## Make a release

The release zip runs on any Apple Silicon Mac, without Homebrew. The libraries are
compiled into the app, so packing it needs a few more tools than a normal build:

```bash
brew install cmake nasm automake libtool wget
release/release_smart_gamepad.sh scrcpy_gamepad_macos_v1.0.0
```

The zip is written to `build/`, next to an unpacked copy for testing. The script and
the release notes are not in Git; they are kept locally in `release/`.

Commit and push first, then open **Releases > Draft a new release** on GitHub:

- **Tag:** `gamepad-v1.0.0`, created from the `smart-gamepad` branch, not `master`
- **Title:** Smart Gamepad v1.0.0
- **Notes and file:** paste the release notes and add the zip

The tag and the file name must match the download link in the README.

## First build result (2026-12-16)

Unmodified scrcpy 5.1, at commit `3d624f8b`.

- **Tools:** Meson 1.12.1, Ninja 1.13.2, Apple clang 16, SDL 3.4.22,
  FFmpeg 9.1, libusb 1.0.30
- **Tests:** 13 of 13 passed
- **Phone:** Xiaomi 17, Android 16, over USB, video at 1200x2608
- **Play check:** works like the Homebrew version

`x/`, `build-debug/` and `scrcpy-server` are ignored by Git.
