# Building this fork on macOS (Apple Silicon)

Short notes for the `smart-gamepad` branch. The full upstream guide is
[build.md](build.md).

[Meson](https://mesonbuild.com) sets up a build folder, and Ninja compiles the
code in it. We only change the Mac app, so the phone-side server is reused as is
and neither Java nor the Android SDK is needed.

## First build

Install the tools and libraries. Homebrew's `scrcpy` also provides the server
file.

```bash
brew install scrcpy meson pkg-config sdl3 ffmpeg libusb
brew install --cask android-platform-tools   # only if adb is missing
```

From the repo folder, copy the server file and check it:

```bash
cp "$(brew --prefix)/share/scrcpy/scrcpy-server" scrcpy-server
shasum -a 256 scrcpy-server
# 5.1: 7adb82c9634e015df3b34d7eef44a2a0fde4cd2a5d302a886e438e47f15c1739
```

The server and this fork must be the same version. If Homebrew has moved past
5.1, download the 5.1 server linked in [build.md](build.md) instead.

Then build:

```bash
meson setup x --buildtype=release --strip -Db_lto=true -Dprebuilt_server="$PWD/scrcpy-server"
ninja -Cx
```

## Run

```bash
./run x --turn-screen-off --max-fps=60 --video-buffer=30
```

`scrcpy` still runs the Homebrew version, which is useful for comparing.

## After changing the code

```bash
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

## First build result (2026-12-16)

Unmodified scrcpy 5.1, at commit `3d624f8b`.

- **Tools:** Meson 1.12.1, Ninja 1.13.2, Apple clang 16, SDL 3.4.22,
  FFmpeg 9.1, libusb 1.0.30
- **Tests:** 13 of 13 passed
- **Phone:** Xiaomi 17, Android 16, over USB, video at 1200x2608
- **Play check:** works like the Homebrew version

`x/`, `build-debug/` and `scrcpy-server` are ignored by Git.
