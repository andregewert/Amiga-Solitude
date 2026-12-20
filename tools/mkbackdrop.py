#!/usr/bin/env python3
"""Draws the table pictures of Solitude (backdrops/*.iff, make backdrops).

Felt: a seamless tile of green felt, 128 x 128 pixels, in 16 shades of the
default table colour (006A2A), so it also looks right on Workbench screens
with few free pens. Two layers of noise that wrap at the edges:

- fibres: white noise smeared along short random strokes, then blurred
  a little (the fine grain of the cloth),
- mottling: a few cosine waves with whole periods per tile (the
  uneven nap seen from afar).

The sum is mapped to the shades with a fixed random seed, so the file
only changes with this script. The ILBM writer comes from mkcards.py.

Usage: mkbackdrop.py <dir> [--preview]
  writes <dir>/Felt.iff; --preview also writes <dir>/Felt.png, the tile
  repeated 3 x 3 (needs Pillow).
"""
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mkcards import write_ilbm  # noqa: E402

SIZE = 128
SHADES = 16
BASE = (0x00, 0x6A, 0x2A)       # the default table colour (settings.h)
SPREAD = 0.16                   # darkest and lightest shade: BASE * (1 -/+ SPREAD)


def fibres(rng):
    """Fine grain: noise smeared along short strokes, wrapping."""
    g = [[0.0] * SIZE for _ in range(SIZE)]
    for _ in range(SIZE * SIZE // 3):
        x, y = rng.randrange(SIZE), rng.randrange(SIZE)
        a = rng.uniform(0, math.pi)
        dx, dy = math.cos(a), math.sin(a)
        v = rng.uniform(-1.0, 1.0)
        for t in range(rng.randint(2, 6)):
            g[int(y + t * dy) % SIZE][int(x + t * dx) % SIZE] += v
    # a small blur (3 x 3, wrapping)
    out = [[0.0] * SIZE for _ in range(SIZE)]
    for y in range(SIZE):
        for x in range(SIZE):
            out[y][x] = sum(g[(y + j) % SIZE][(x + i) % SIZE] * (2 if i == j == 0 else 1)
                            for j in (-1, 0, 1) for i in (-1, 0, 1)) / 10.0
    return out


def mottling(rng):
    """Low frequencies: cosines with whole periods per tile."""
    waves = [(rng.randint(-3, 3), rng.randint(1, 3), rng.uniform(0, 2 * math.pi), rng.uniform(0.5, 1.0))
             for _ in range(5)]
    return [[sum(a * math.cos(2 * math.pi * (fx * x + fy * y) / SIZE + p) for fx, fy, p, a in waves)
             for x in range(SIZE)] for y in range(SIZE)]


def normalise(g):
    """Scale to a standard deviation of 1 around 0."""
    vals = [v for row in g for v in row]
    mean = sum(vals) / len(vals)
    sd = math.sqrt(sum((v - mean) ** 2 for v in vals) / len(vals)) or 1.0
    return [[(v - mean) / sd for v in row] for row in g]


def felt():
    """The tile as palette and pixel indices."""
    rng = random.Random(1994)
    f, m = normalise(fibres(rng)), normalise(mottling(rng))
    palette = []
    for i in range(SHADES):
        k = 1.0 - SPREAD + 2 * SPREAD * i / (SHADES - 1)
        palette.append(tuple(min(255, round(c * k)) for c in BASE))
    pixels = []
    for y in range(SIZE):
        for x in range(SIZE):
            v = 0.75 * f[y][x] + 0.45 * m[y][x] + rng.uniform(-0.25, 0.25)
            i = int((v / 2.5 + 1.0) / 2.0 * SHADES)     # about +-2.5 sd over the shades
            pixels.append(max(0, min(SHADES - 1, i)))
    return palette, pixels


def main():
    args = sys.argv[1:]
    preview = "--preview" in args
    if preview:
        args.remove("--preview")
    if len(args) != 1:
        sys.exit(__doc__)
    out = args[0]
    os.makedirs(out, exist_ok=True)
    palette, pixels = felt()
    write_ilbm(os.path.join(out, "Felt.iff"), SIZE, SIZE, palette, pixels, (1, 1))
    if preview:
        from PIL import Image
        tile = Image.new("RGB", (SIZE, SIZE))
        tile.putdata([palette[i] for i in pixels])
        img = Image.new("RGB", (3 * SIZE, 3 * SIZE))
        for y in range(3):
            for x in range(3):
                img.paste(tile, (x * SIZE, y * SIZE))
        img.save(os.path.join(out, "Felt.png"))


if __name__ == "__main__":
    main()
