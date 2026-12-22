#!/usr/bin/env python3
"""Writes a small made-up music library for testing Music+, using only the standard library.

Each song is a short tone melody in a WAV file with ID3 tags. The albums cover the cases the
app handles differently: a folder cover and an embedded cover, synced lyrics in .lrc files
and embedded lyrics, songs with no lyrics, an album with no cover, a long title, loose
files with missing tags, and two .m3u8 playlists. With --many-scripts it adds an album whose titles are in other
languages and scripts, to check that every character draws.

    python3 tools/make_test_songs.py [--many-scripts] [output directory]

The default output is test_music/generated_library/, which Git ignores.
"""

import math
import random
import struct
import sys
import zlib
from pathlib import Path

SAMPLE_RATE = 16000
LYRIC_LINES = [
    "Headlights paint the empty road",
    "Every sign is pointing home",
    "Radio hums a song we know",
    "Counting stars we used to own",
    "Hold the wheel and let it go",
    "Morning waits beyond the glow",
    "Paper boats on silver streams",
    "Whisper all the things we mean",
]

ALBUMS = [
    {
        "folder": "Neon Harbor/Night Drive",
        "artist": "Neon Harbor",
        "album": "Night Drive",
        "year": "2021",
        "genre": "Synthwave",
        "cover": ("folder", (40, 30, 110), (230, 70, 160)),
        "tracks": [
            ("Coastline", 62, "lrc"),
            ("Tail Lights", 48, "lrc"),
            ("A Very Long Song Title That Keeps Going Past the Edge of the Screen", 55, None),
            ("Last Exit", 70, "embedded"),
        ],
    },
    {
        "folder": "Mira Sol/Paper Lanterns",
        "artist": "Mira Sol",
        "album": "Paper Lanterns",
        "year": "2019",
        "genre": "Folk",
        "cover": ("embedded", (250, 150, 60), (120, 40, 30)),
        "tracks": [
            ("Lantern Song", 58, "lrc"),
            ("Rivers", 44, None),
            ("Small Hours", 66, None),
        ],
    },
    {
        "folder": "The Quiet Rooms/Field Notes",
        "artist": "The Quiet Rooms",
        "album": "Field Notes",
        "year": "2023",
        "genre": "Ambient",
        "cover": None,
        "tracks": [
            ("Morning Static", 52, None),
            ("Window Seat", 60, "lrc"),
            ("Hum", 40, None),
        ],
    },
]

# Titles in many scripts, to check that every character draws: Traditional Chinese, rare
# Japanese kanji, Korean, accented Latin, Greek, and Cyrillic. Only with --many-scripts.
MANY_SCRIPTS_ALBUM = {
    "folder": "絲路樂團/經典與塵埃",
    "artist": "絲路樂團",
    "album": "經典與塵埃",
    "year": "2020",
    "genre": "Pop",
    "cover": ("folder", (30, 90, 70), (200, 170, 90)),
    "tracks": [
        ("塵埃落定的運命", 45, None),
        ("廻る夜に・駆ける光～", 42, "lrc"),
        ("운명의 노래", 40, None),
        ("Café Déjà Vu", 38, None),
        ("Ελληνικό τραγούδι", 36, None),
        ("Русская песня", 36, None),
    ],
}

LOOSE = [
    # (file name, tags or None)
    ("Untitled Demo.wav", None),
    ("Voice Memo 2.wav", {"TIT2": "Voice Memo 2", "TPE1": "Unknown Friend"}),
]

# Playlists in a Playlists folder, with paths relative to it: one mixing every album and a
# loose file, and one listing a song twice (it shows once) and a song that isn't in the library.
PLAYLISTS = [
    ("Road Trip", [
        "Neon Harbor/Night Drive/01 - Coastline.wav",
        "Mira Sol/Paper Lanterns/02 - Rivers.wav",
        "The Quiet Rooms/Field Notes/02 - Window Seat.wav",
        "Voice Memo 2.wav",
        "Neon Harbor/Night Drive/04 - Last Exit.wav",
    ]),
    ("Late Night", [
        "The Quiet Rooms/Field Notes/03 - Hum.wav",
        "Mira Sol/Paper Lanterns/03 - Small Hours.wav",
        "The Quiet Rooms/Field Notes/03 - Hum.wav",
        "Neon Harbor/Night Drive/05 - Not In The Library.wav",
    ]),
]


def melody(seed, seconds):
    """A simple tone melody: a pentatonic tune over a soft bass note, 16-bit mono."""
    rng = random.Random(seed)
    root = rng.choice([196.0, 220.0, 246.9, 261.6, 293.7])
    scale = [0, 2, 4, 7, 9, 12, 14, 16]
    beat = rng.choice([0.25, 0.3, 0.35])
    total = int(seconds * SAMPLE_RATE)
    samples = bytearray()
    position = 0
    while position < total:
        length = int(beat * rng.choice([1, 1, 2]) * SAMPLE_RATE)
        length = min(length, total - position)
        note = root * 2 ** (rng.choice(scale) / 12)
        bass = root / 2
        step_note = 2 * math.pi * note / SAMPLE_RATE
        step_bass = 2 * math.pi * bass / SAMPLE_RATE
        for i in range(length):
            envelope = min(1.0, i / 200) * math.exp(-3.0 * i / max(length, 1))
            value = 0.45 * envelope * math.sin(step_note * i)
            value += 0.12 * math.sin(step_bass * (position + i))
            samples += struct.pack("<h", int(value * 32767))
        position += length
    return bytes(samples)


def png(size, top, bottom):
    """A square cover: a vertical gradient with a soft circle, as PNG bytes."""
    rows = bytearray()
    center = size / 2
    for y in range(size):
        t = y / (size - 1)
        base = [int(a + (b - a) * t) for a, b in zip(top, bottom)]
        rows.append(0)
        for x in range(size):
            distance = math.hypot(x - center, y - center * 0.9) / size
            glow = max(0.0, 0.32 - distance) * 2.2
            rows += bytes(min(255, int(c + (255 - c) * glow)) for c in base)

    def chunk(kind, data):
        crc = zlib.crc32(kind + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", crc)

    header = struct.pack(">IIBBBBB", size, size, 8, 2, 0, 0, 0)
    pixels = zlib.compress(bytes(rows), 9)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", pixels) + chunk(b"IEND", b"")


def syncsafe(value):
    return bytes([(value >> 21) & 0x7F, (value >> 14) & 0x7F, (value >> 7) & 0x7F, value & 0x7F])


def id3(tags, lyrics=None, cover=None):
    """An ID3v2.4 tag with UTF-8 text frames, optional unsynced lyrics, and a front cover."""
    frames = b""

    def frame(name, body):
        return name.encode() + syncsafe(len(body)) + b"\x00\x00" + body

    for name, text in tags.items():
        frames += frame(name, b"\x03" + text.encode("utf-8"))
    if lyrics:
        frames += frame("USLT", b"\x03" + b"eng" + b"\x00" + lyrics.encode("utf-8"))
    if cover:
        frames += frame("APIC", b"\x03" + b"image/png\x00" + b"\x03" + b"\x00" + cover)
    return b"ID3\x04\x00\x00" + syncsafe(len(frames)) + frames


def wav(pcm, tag=None):
    """A mono 16-bit WAV, with the ID3 tag in an "id3 " chunk where TagLib reads it."""
    fmt = struct.pack("<HHIIHH", 1, 1, SAMPLE_RATE, SAMPLE_RATE * 2, 2, 16)
    body = b"WAVE" + b"fmt " + struct.pack("<I", len(fmt)) + fmt
    body += b"data" + struct.pack("<I", len(pcm)) + pcm + (b"\x00" if len(pcm) % 2 else b"")
    if tag:
        body += b"id3 " + struct.pack("<I", len(tag)) + tag + (b"\x00" if len(tag) % 2 else b"")
    return b"RIFF" + struct.pack("<I", len(body)) + body


def lyric_lines(seconds, seed):
    rng = random.Random(seed)
    lines = rng.sample(LYRIC_LINES, 6)
    gap = (seconds - 6) / len(lines)
    return [(3 + i * gap, line) for i, line in enumerate(lines)]


def lrc(lines):
    return "".join(f"[{int(t // 60):02d}:{t % 60:05.2f}]{line}\n" for t, line in lines)


def main():
    default = Path(__file__).resolve().parent.parent / "test_music" / "generated_library"
    args = sys.argv[1:]
    albums = list(ALBUMS)
    if "--many-scripts" in args:
        args.remove("--many-scripts")
        albums.append(MANY_SCRIPTS_ALBUM)
    root = Path(args[0]) if args else default
    root.mkdir(parents=True, exist_ok=True)
    seed = 1
    for album in albums:
        folder = root / album["folder"]
        folder.mkdir(parents=True, exist_ok=True)
        cover = None
        if album["cover"]:
            where, top, bottom = album["cover"]
            image = png(300, top, bottom)
            if where == "folder":
                (folder / "cover.png").write_bytes(image)
            else:
                cover = image
        for number, (title, seconds, lyrics) in enumerate(album["tracks"], start=1):
            seed += 1
            tags = {
                "TIT2": title,
                "TPE1": album["artist"],
                "TALB": album["album"],
                "TRCK": f"{number}/{len(album['tracks'])}",
                "TDRC": album["year"],
                "TCON": album["genre"],
            }
            lines = lyric_lines(seconds, seed) if lyrics else None
            embedded = lrc(lines) if lyrics == "embedded" else None
            path = folder / f"{number:02d} - {title}.wav"
            path.write_bytes(wav(melody(seed, seconds), id3(tags, embedded, cover)))
            if lyrics == "lrc":
                path.with_suffix(".lrc").write_text(lrc(lines), encoding="utf-8")
            print(path.relative_to(root))
    for name, tags in LOOSE:
        seed += 1
        path = root / name
        path.write_bytes(wav(melody(seed, 35), id3(tags) if tags else None))
        print(path.relative_to(root))
    playlists = root / "Playlists"
    playlists.mkdir(exist_ok=True)
    for name, entries in PLAYLISTS:
        path = playlists / f"{name}.m3u8"
        lines = ["#EXTM3U", f"#PLAYLIST:{name}"] + [f"../{entry}" for entry in entries]
        path.write_text("\n".join(lines) + "\n", encoding="utf-8")
        print(path.relative_to(root))
    print(f"Wrote the test library to {root}")


if __name__ == "__main__":
    main()
