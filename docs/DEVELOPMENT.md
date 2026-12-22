# Build Music+ from source

[Back to Music+](../README.md)

## Requirements

The source requires CMake 3.16 or newer, a C++17 compiler, Git, Python 3 and zlib.
The SDL desktop build also requires SDL2 development headers. For example, on
Debian or Ubuntu:

```sh
sudo apt install build-essential cmake git python3 pkg-config libsdl2-dev zlib1g-dev
```

From the [source repository](https://github.com/momo20261121/MusicPlus) root,
fetch the versioned libraries specified in `repos.json`:

```sh
./bootstrap.sh
```

The script checks out dependency releases under `dependencies/` and initializes
TagLib's submodules. It needs network access.

## Desktop build and tests

```sh
cmake -S . -B build/desktop -DMUSIC_USE_SDL=ON -DBUILD_TESTING=ON
cmake --build build/desktop --parallel 4
ctest --test-dir build/desktop --output-on-failure
```

The executable is `dist/desktop/M5CardputerZero-Music`. Create the synthetic test
library using Python 3, then open a 2× preview (640 × 340 pixels):

```sh
python3 tools/make_test_songs.py
MUSIC_SDL_ZOOM=2 MUSIC_LIBRARY_DIRS="$PWD/test_music/generated_library" \
  ./dist/desktop/M5CardputerZero-Music
```

For an isolated preview, create a temporary directory with `mktemp -d` and set
`XDG_CONFIG_HOME`, `XDG_DATA_HOME`, and `XDG_CACHE_HOME` to separate subdirectories
inside it before launching. This keeps test settings, history and the database
away from your usual library.

The generated library includes 12 tone melodies, albums with and without
artwork, synchronized lyrics, unusual tags, and two playlists. See the
`test_music/README.md` in the source tree for optional downloaded test libraries.

## CardputerZero package

On native ARM64 Linux, install the build dependencies, `dpkg-dev` and `binutils`.
On an x86-64 Linux cross-build host, also install `gcc-aarch64-linux-gnu`,
`g++-aarch64-linux-gnu`, `binutils-aarch64-linux-gnu` and an ARM64 zlib library.
On Debian, enabling the `arm64` multiarch architecture lets you install
`zlib1g:arm64` from the appropriate package sources.

```sh
./packaging/deb/package_deb.sh
```

The script uses the framebuffer backend and PulseAudio for the device build,
validates the AArch64 executable and writes:

```text
dist/M5CardputerZero-MusicPlus
dist/music-plus_0.2.0_1_arm64.deb
```

Use `PARALLEL=4` to limit parallel compilation or set `CMAKE` to the path of a
specific CMake executable. `CMAKE_BUILD_TYPE` defaults to `Release`.

Install the resulting package using the [installation guide](INSTALLATION.md).

## Build configuration

| CMake option | Purpose |
| --- | --- |
| `MUSIC_USE_SDL` | Desktop SDL display and input when on, Linux framebuffer when off |
| `MUSIC_USE_PULSEAUDIO` | PulseAudio audio backend |
| `BUILD_TESTING` | Build and register the CTest suites |
| `MUSIC_BIN_NAME` | Override the executable name |
| `MUSIC_OUTPUT_DIR` | Override the binary output directory |
| `MUSIC_DEVICE_ASSETS_DIR` | Installed device assets directory |

| Environment variable | Purpose |
| --- | --- |
| `MUSIC_LIBRARY_DIRS` | Colon-separated music library roots |
| `XDG_MUSIC_DIR` | Default music directory when library roots are unset |
| `MUSIC_SDL_ZOOM` | Scale the SDL window |
| `MUSIC_ACCEL_DIR` | Override accelerometer sysfs directory for motion testing |
| `MUSIC_KEYBOARD_DEVICE` | Override the Linux keypad device |
| `MUSIC_BACKLIGHT_PATH` | Override the device backlight path |
| `XDG_CONFIG_HOME`, `XDG_DATA_HOME`, `XDG_CACHE_HOME` | Override user state locations |

For motion testing, `MUSIC_ACCEL_DIR` can point to a directory containing
`in_accel_x_raw`, `in_accel_y_raw`, `in_accel_z_raw` and `in_accel_scale`.
