#!/usr/bin/env python3
"""Draws the Repeat Off, Repeat All, and Repeat One icons to match the Shuffle and In order icons.

All three are the same loop of two arrows, with 2 px strokes in a box about 16×14 px like the
other mode icons: Repeat One adds a 1 inside, and Repeat Off crosses the loop out. Needs Pillow.

    python3 tools/make_repeat_icons.py
"""

from pathlib import Path

from PIL import Image, ImageDraw

IMAGES = Path(__file__).resolve().parent.parent / "assets" / "images"
SIZE = 20
SCALE = 16  # supersampling for smooth edges
STROKE = 2.0
INK = 245  # matches the other icons' solid strokes


def px(value):
    return round(value * SCALE)


def loop(draw):
    """Two runs of a rounded rectangle, each ending in an arrowhead. Strokes sit on whole pixels."""
    width = px(STROKE)
    radius = 2.5
    left, right, top, bottom = 4.0, 16.0, 6.0, 14.0
    # Top run: up the left side, around the corner, and right to an arrow.
    draw.line([(px(left), px(10.5)), (px(left), px(top + radius))], fill=255, width=width)
    draw.arc([px(left - STROKE / 2), px(top - STROKE / 2), px(left + 2 * radius + STROKE / 2),
              px(top + 2 * radius + STROKE / 2)], 180, 270, fill=255, width=width)
    draw.line([(px(left + radius), px(top)), (px(14.5), px(top))], fill=255, width=width)
    draw.polygon([(px(14), px(top - 3)), (px(18), px(top)), (px(14), px(top + 3))], fill=255)
    # Bottom run: down the right side, around the corner, and left to an arrow.
    draw.line([(px(right), px(9.5)), (px(right), px(bottom - radius))], fill=255, width=width)
    draw.arc([px(right - 2 * radius - STROKE / 2), px(bottom - 2 * radius - STROKE / 2), px(right + STROKE / 2),
              px(bottom + STROKE / 2)], 0, 90, fill=255, width=width)
    draw.line([(px(right - radius), px(bottom)), (px(5.5), px(bottom))], fill=255, width=width)
    draw.polygon([(px(6), px(bottom - 3)), (px(2), px(bottom)), (px(6), px(bottom + 3))], fill=255)


def one(draw):
    """A small 1 in the middle of the loop, on whole pixels."""
    draw.rectangle([px(9), px(8), px(11), px(12)], fill=255)
    draw.rectangle([px(8), px(8), px(9), px(9)], fill=255)


def render(mask):
    alpha = mask.resize((SIZE, SIZE), Image.LANCZOS).point(lambda value: value * INK // 255)
    image = Image.new("RGBA", (SIZE, SIZE), (255, 255, 255, 0))
    image.putalpha(alpha)
    return image


def main():
    canvas = (SIZE * SCALE, SIZE * SCALE)

    all_mask = Image.new("L", canvas, 0)
    loop(ImageDraw.Draw(all_mask))
    render(all_mask).save(IMAGES / "playback_mode_repeat_all.png")

    one_mask = all_mask.copy()
    one(ImageDraw.Draw(one_mask))
    render(one_mask).save(IMAGES / "playback_mode_repeat_one.png")

    # Off: cut a gap along a slash through the loop, then draw the slash in it.
    off_mask = all_mask.copy()
    start, end = (px(3.5), px(17.5)), (px(16.5), px(2.5))
    ImageDraw.Draw(off_mask).line([start, end], fill=0, width=px(STROKE + 2.4))
    ImageDraw.Draw(off_mask).line([start, end], fill=255, width=px(STROKE))
    render(off_mask).save(IMAGES / "playback_mode_repeat_off.png")


if __name__ == "__main__":
    main()
