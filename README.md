# Music+

An enhanced local music player for **M5Stack CardputerZero**.

Music+ builds on the original [CardputerZero Music](https://github.com/CardputerZero/Music)
app, keeping its animated Cover Flow album browser, artwork and synchronized
lyrics. It adds more ways to discover music, organize a listening queue and
enjoy your collection on the go.

<p align="center">
  <img src="docs/images/browse.png" width="480" alt="Browse albums in Music+ Cover Flow">
</p>

## What's new in Music+

- **A more versatile library.** Search by song, artist or album, browse your own
  playlists, and sort music by artist, release date, recently played or recently
  added. Your library updates automatically when you add new music.
- **A new way to browse.** Tilt the CardputerZero to scroll through your covers,
  shake it to discover another album or playlist, or shuffle your whole library
  from the home screen.
- **An editable play queue.** See what comes next, add or rearrange songs and play
  entire albums and playlists. Shuffle and repeat independently, and resume
  your listening session after reopening the app.
- **An improved listening experience.** A refreshed Now Playing screen, gapless
  playback, rewind and fast-forward, convenient playback shortcuts and wider
  language support for song titles.
- **Sound adjustment.** A 10-band equalizer with automatic preamp and loudness
  matching, plus loudness levelling to even out volume across your collection.
- **Made for portable listening.** A sleep timer, customizable screen timeout
  and status bar, and an optional Wi-Fi battery saver where device permissions allow.

| Now Playing | Play queue |
| :---: | :---: |
| <img src="docs/images/now-playing.png" width="320" alt="Now Playing with album artwork and controls"> | <img src="docs/images/queue.png" width="320" alt="Editable play queue"> |
| **Search** | **Equalizer** |
| <img src="docs/images/search.png" width="320" alt="Searching the music library"> | <img src="docs/images/equalizer.png" width="320" alt="Ten-band graphic equalizer"> |

*Screenshots use the included sample test library.*

Music+ plays local MP3, FLAC, WAV and Ogg Vorbis files from your own music library.

## Get started

Music+ installs alongside the official Music app with its own launcher entry
and settings. You can find published packages on the
[Releases page](https://github.com/momo20261121/MusicPlus/releases).

1. Follow the [installation guide](docs/INSTALLATION.md) to install Music+.
2. Copy your songs into the `Music` folder on your CardputerZero.
3. Launch Music+ and browse your covers with the arrow keys. Press Enter to
   open an album and `H` for help.

[Read the user guide →](docs/USER_GUIDE.md)

## Build from source

See the [build instructions](docs/DEVELOPMENT.md) for the desktop preview and
CardputerZero package.

## Credits and license

Thank you to the original CardputerZero Music developers and the open-source
projects that make Music+ possible.

Original Music+ contributions are licensed under the [MIT License](LICENSE).
Inherited CardputerZero Music code and third-party components are subject to
their respective copyright and license terms. See the
[licensing and attribution notices](THIRD_PARTY_NOTICES.md).
