# Installation and updates

[Back to Music+](../README.md) · [User guide](USER_GUIDE.md)

## CardputerZero

Music+ targets CardputerZero's ARM64 Linux environment with APPLaunch. When a
release is available, obtain its `music-plus_<version>_1_arm64.deb` package from
[GitHub Releases](https://github.com/momo20261121/MusicPlus/releases). Transfer
it to your device and install it in a terminal on the device from the directory
where you copied the package.

```sh
sudo apt install ./music-plus_0.2.0_1_arm64.deb
```

Launch **Music+** from APPLaunch. To update, install the package for the newer
version in the same way. The package depends on the standard C/C++ runtime, zlib
and PulseAudio, and recommends fontconfig and Noto CJK fonts for wider script
coverage.

Music+ uses its own package name (`music-plus`), launcher entry and asset folder.
It can coexist with the official `m5cardputerzero-music` application.

## Add your music

Copy your music into the device's `Music` directory in your home folder, or use
`MUSIC_LIBRARY_DIRS` to specify other folders when launching Music+ from a shell.
The player scans music in the background and watches for file changes.

For example, to launch from a terminal with two different library folders:

```sh
MUSIC_LIBRARY_DIRS="$HOME/Music:/path/to/another/library" \
  /usr/share/APPLaunch/bin/M5CardputerZero-MusicPlus
```

The [user guide](USER_GUIDE.md) explains playlists, cover art, lyrics, controls
and playback settings.

## Application files and data

| Item | Location |
| --- | --- |
| Executable | `/usr/share/APPLaunch/bin/M5CardputerZero-MusicPlus` |
| Installed assets | `/usr/share/MusicPlus/` |
| Installed documentation | `/usr/share/doc/music-plus/` |
| Settings | `$XDG_CONFIG_HOME/MusicPlus/settings.conf` |
| Library index | `$XDG_DATA_HOME/MusicPlus/library.db` |
| Queue | `$XDG_DATA_HOME/MusicPlus/queue.tsv` |
| Play history | `$XDG_DATA_HOME/MusicPlus/play_history.tsv` |
| Cache | `$XDG_CACHE_HOME/MusicPlus/` |

The default XDG directories are `~/.config`, `~/.local/share` and `~/.cache`.
On the first run, Music+ can copy settings, queue and history from an earlier
`Music` state directory when its own config and data directories are absent.
Back up the config and data directories to keep your settings and playback
history.

## Uninstall

```sh
sudo apt remove music-plus
```

The package manager removes installed application files. Music files and user
state reside in the user's library and XDG directories.

## Desktop preview

For building and running Music+ on a desktop, see the
[development guide](DEVELOPMENT.md).
