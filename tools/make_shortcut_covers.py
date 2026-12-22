#!/usr/bin/env python3
"""Draws the Shuffle All and Now Playing covers in the flat style of all-music.jpg: a flat
background, a lighter tilted square, and a large cream glyph. Needs Pillow.

    python3 tools/make_shortcut_covers.py assets/covers
"""
import math
import sys

from PIL import Image, ImageDraw

N = 256
K = 4  # supersampling
CREAM = (252, 235, 205)


def s(v):
    return int(round(v * K))


def tilted_square(d, cx, cy, size, angle_deg, color):
    a = math.radians(angle_deg)
    pts = []
    for dx, dy in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
        x = dx * size / 2
        y = dy * size / 2
        pts.append((s(cx + x * math.cos(a) - y * math.sin(a)), s(cy + x * math.sin(a) + y * math.cos(a))))
    d.polygon(pts, fill=color)


def stroke(d, pts, width, color):
    w = s(width)
    scaled = [(s(x), s(y)) for x, y in pts]
    d.line(scaled, fill=color, width=w, joint="curve")
    for x, y in (scaled[0], scaled[-1]):
        d.ellipse((x - w / 2, y - w / 2, x + w / 2, y + w / 2), fill=color)


def bezier(p0, p1, p2, p3, steps=64):
    out = []
    for i in range(steps + 1):
        t = i / steps
        u = 1 - t
        out.append((
            u**3 * p0[0] + 3 * u * u * t * p1[0] + 3 * u * t * t * p2[0] + t**3 * p3[0],
            u**3 * p0[1] + 3 * u * u * t * p1[1] + 3 * u * t * t * p2[1] + t**3 * p3[1],
        ))
    return out


def rounded_triangle(d, pts, radius, color):
    # Inset polygon plus circles at the corners gives evenly rounded corners.
    cx = sum(p[0] for p in pts) / 3
    cy = sum(p[1] for p in pts) / 3
    inset = []
    for x, y in pts:
        dx, dy = cx - x, cy - y
        length = math.hypot(dx, dy)
        inset.append((x + dx / length * radius * 2, y + dy / length * radius * 2))
    for i in range(3):
        a, b = inset[i], inset[(i + 1) % 3]
        stroke(d, [a, b], radius * 2, color)
    d.polygon([(s(x), s(y)) for x, y in inset], fill=color)


def arrow_head(d, tip, direction_deg, length, color):
    a = math.radians(direction_deg)
    back = (tip[0] - length * math.cos(a), tip[1] - length * math.sin(a))
    half = length * 0.78
    left = (back[0] + half * math.sin(a), back[1] - half * math.cos(a))
    right = (back[0] - half * math.sin(a), back[1] + half * math.cos(a))
    rounded_triangle(d, [tip, left, right], 3.5, color)


def shuffle_all(path):
    bg, square = (40, 132, 176), (68, 168, 206)
    im = Image.new("RGB", (N * K, N * K), bg)
    d = ImageDraw.Draw(im)
    tilted_square(d, 124, 132, 156, -8, square)
    w = 22
    # Two crossing strands, each ending in an arrowhead on the right.
    a = bezier((52, 176), (112, 176), (124, 92), (176, 92))
    b = bezier((52, 92), (112, 92), (124, 176), (176, 176))
    stroke(d, b, w, CREAM)
    # A gap in the lower strand shows which one passes over.
    stroke(d, bezier((60, 176), (112, 176), (124, 92), (172, 92)), w + 12, square)
    stroke(d, a, w, CREAM)
    arrow_head(d, (212, 92), 0, 40, CREAM)
    arrow_head(d, (212, 176), 0, 40, CREAM)
    im.resize((N, N), Image.LANCZOS).save(path)


def now_playing(path):
    bg, square = (44, 158, 96), (78, 188, 126)
    im = Image.new("RGB", (N * K, N * K), bg)
    d = ImageDraw.Draw(im)
    tilted_square(d, 124, 132, 156, -8, square)
    rounded_triangle(d, [(58, 80), (58, 192), (146, 136)], 10, CREAM)
    w = 17
    for radius in (26, 56):
        arc = [(138 + radius * math.cos(math.radians(t)), 136 + radius * math.sin(math.radians(t)))
               for t in range(-40, 41, 2)]
        stroke(d, arc, w, CREAM)
    im.resize((N, N), Image.LANCZOS).save(path)


if __name__ == "__main__":
    out = sys.argv[1]
    shuffle_all(f"{out}/shuffle-all.png")
    now_playing(f"{out}/now-playing.png")
