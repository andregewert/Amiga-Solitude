#!/usr/bin/env python3
"""Draws the table pictures of Solitude (backdrops/*.iff, make backdrops).

Every picture is a seamless tile of 128 x 128 pixels in 16 colours, a
ramp between a dark and a light shade, so it also looks right on
Workbench screens with few free pens. All noise wraps at the edges of
the tile and comes from a fixed random seed per picture, so the files
only change with this script.

- Felt, FeltBlue, FeltRed: fibres (white noise smeared along strokes of
  two to five pixels, not blurred: a fine grain) over a faint mottling
  (cosine waves with whole periods per tile). Felt has the default table colour (006A2A).
- Wood: two planks with a seam, long grain lines along them that bend
  gently, fine fibres in between.
- Slate: dark layers running slightly askew, fine grain, light flakes.
- Marble: grey, with soft veins of turbulent noise.
- Linen: a plain weave of single-pixel threads; every thread has its own
  shade and thicker places (slubs), crossings alternate over and under.

The ILBM writer comes from mkcards.py.

Usage: mkbackdrop.py <dir> [--preview]
  writes <dir>/<Name>.iff; --preview also writes <dir>/<Name>.png, the
  tile repeated 3 x 3 (needs Pillow).
"""
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mkcards import write_ilbm  # noqa: E402

SIZE = 128
SHADES = 16


# --- noise that wraps at the edges of the tile ------------------------------

def grid(value=0.0):
    """A SIZE x SIZE grid."""
    return [[value] * SIZE for _ in range(SIZE)]


def value_noise(rng, cells, cells_y=None):
    """Smooth noise: random values on a lattice of cells x cells_y (default
    square, wrapping), interpolated with a smooth step. Fewer cells along
    x than along y make streaks along x."""
    cy = cells_y or cells
    lat = [[rng.uniform(-1.0, 1.0) for _ in range(cells)] for _ in range(cy)]
    out = grid()
    for y in range(SIZE):
        fy = y * cy / SIZE
        y0 = int(fy)
        ty = fy - y0
        ty = ty * ty * (3 - 2 * ty)
        for x in range(SIZE):
            fx = x * cells / SIZE
            x0 = int(fx)
            tx = fx - x0
            tx = tx * tx * (3 - 2 * tx)
            a = lat[y0 % cy][x0 % cells]
            b = lat[y0 % cy][(x0 + 1) % cells]
            c = lat[(y0 + 1) % cy][x0 % cells]
            d = lat[(y0 + 1) % cy][(x0 + 1) % cells]
            out[y][x] = (a + (b - a) * tx) * (1 - ty) + (c + (d - c) * tx) * ty
    return out


def fractal(rng, cells, octaves):
    """Value noise in octaves (each twice the cells, half the weight)."""
    out = grid()
    w = 1.0
    for _ in range(octaves):
        n = value_noise(rng, cells)
        for y in range(SIZE):
            for x in range(SIZE):
                out[y][x] += w * n[y][x]
        cells *= 2
        w *= 0.5
    return out


def blur(g):
    """A small blur (3 x 3, wrapping)."""
    return [[sum(g[(y + j) % SIZE][(x + i) % SIZE] * (2 if i == j == 0 else 1)
                 for j in (-1, 0, 1) for i in (-1, 0, 1)) / 10.0
             for x in range(SIZE)] for y in range(SIZE)]


def normalise(g):
    """Scale to a standard deviation of 1 around 0."""
    vals = [v for row in g for v in row]
    mean = sum(vals) / len(vals)
    sd = math.sqrt(sum((v - mean) ** 2 for v in vals) / len(vals)) or 1.0
    return [[(v - mean) / sd for v in row] for row in g]


def ramp(dark, light):
    """SHADES colours from dark to light."""
    return [tuple(round(d + (l - d) * i / (SHADES - 1)) for d, l in zip(dark, light))
            for i in range(SHADES)]


def shade(base, k):
    """base scaled by k (clipped)."""
    return tuple(min(255, round(c * k)) for c in base)


def quantise(values, rng, spread=2.5, dither=0.25):
    """Pixel indices from values around 0 (about +-spread over the shades),
    with a little random dither against bands."""
    pixels = []
    for y in range(SIZE):
        for x in range(SIZE):
            v = values[y][x] + rng.uniform(-dither, dither)
            i = int((v / spread + 1.0) / 2.0 * SHADES)
            pixels.append(max(0, min(SHADES - 1, i)))
    return pixels


# --- the pictures -----------------------------------------------------------

def felt(base, seed):
    """Felt in the colour base: many short fibres, no blur (a fine grain),
    over a faint mottling."""
    rng = random.Random(seed)
    g = grid()
    for _ in range(SIZE * SIZE):
        x, y = rng.randrange(SIZE), rng.randrange(SIZE)
        a = rng.uniform(0, math.pi)
        dx, dy = math.cos(a), math.sin(a)
        v = rng.uniform(-1.0, 1.0)
        for t in range(rng.randint(2, 5)):
            g[int(y + t * dy) % SIZE][int(x + t * dx) % SIZE] += v
    f = normalise(g)
    waves = [(rng.randint(-3, 3), rng.randint(1, 3), rng.uniform(0, 2 * math.pi), rng.uniform(0.5, 1.0))
             for _ in range(5)]
    m = normalise([[sum(a * math.cos(2 * math.pi * (fx * x + fy * y) / SIZE + p) for fx, fy, p, a in waves)
                    for x in range(SIZE)] for y in range(SIZE)])
    values = [[0.9 * f[y][x] + 0.25 * m[y][x] for x in range(SIZE)] for y in range(SIZE)]
    return ramp(shade(base, 0.80), shade(base, 1.20)), quantise(values, rng, dither=0.15)


def wood(seed):
    """Two planks of 64 pixels: long grain lines along x that bend gently,
    fine streaks between them and a seam."""
    rng = random.Random(seed)
    bend = normalise(value_noise(rng, 3, 4))            # slow bends of the grain
    streaks = normalise(value_noise(rng, 4, 64))        # fine fibres along x
    values = grid()
    for plank in range(2):
        lines = rng.choice((6, 7, 8))                   # grain lines across a plank
        phase = rng.random()
        for yy in range(64):
            y = plank * 64 + yy
            for x in range(SIZE):
                t = lines * yy / 64.0 + phase + 0.25 * bend[y][x]
                r = t - math.floor(t)
                line = max(0.0, 1.0 - abs(r - 0.5) / 0.12)   # a dark line in each period
                v = 0.5 * math.sin(2 * math.pi * t) - 1.2 * line + 0.8 * streaks[y][x]
                if yy == 0:                               # the seam between the planks
                    v = -3.5
                elif yy in (1, 63):
                    v -= 0.8
                values[y][x] = v
    values = normalise(values)
    return ramp((0x4a, 0x2c, 0x16), (0xb0, 0x76, 0x42)), quantise(values, rng, spread=2.6, dither=0.2)


def linen(seed):
    """A plain weave: threads of one pixel, over and under in turn."""
    rng = random.Random(seed)
    rows = [rng.gauss(0, 0.6) for _ in range(SIZE)]     # shade of each thread
    cols = [rng.gauss(0, 0.6) for _ in range(SIZE)]
    slub_r = normalise(fractal(rng, 8, 2))              # thicker places along the threads
    slub_c = normalise(fractal(rng, 8, 2))
    cloth = normalise(fractal(rng, 2, 2))               # slight unevenness of the cloth
    values = grid()
    for y in range(SIZE):
        for x in range(SIZE):
            if (x + y) & 1:                             # the weft lies on top
                v = rows[y] + 0.3 * slub_r[y][x] + 0.5
            else:                                       # the warp lies on top
                v = cols[x] + 0.3 * slub_c[x][y] - 0.1
            # the gaps between the threads: a little darker every other crossing
            if x & 1 and y & 1:
                v -= 0.6
            values[y][x] = v + 0.1 * cloth[y][x]
    values = normalise(values)
    return ramp((0x5c, 0x52, 0x40), (0xb4, 0xa6, 0x88)), quantise(values, rng, spread=2.4, dither=0.15)


def slate(seed):
    """Dark slate: cleavage layers running slightly askew, fine grain and a
    few lighter flakes."""
    rng = random.Random(seed)
    layers = normalise(value_noise(rng, 2, 16))         # long, flat layers along x
    shift = normalise(value_noise(rng, 2, 2))
    grain = normalise(blur(value_noise(rng, 64)))
    values = grid()
    for y in range(SIZE):
        for x in range(SIZE):
            # the layers run one row down per tile width: still seamless
            ly = (y + x // (SIZE // 2) + int(3 * shift[y][x])) % SIZE
            values[y][x] = 0.7 * layers[ly][x] + 0.7 * grain[y][x]
    for _ in range(40):                                  # flakes: short light dashes
        x, y = rng.randrange(SIZE), rng.randrange(SIZE)
        for t in range(rng.randint(2, 5)):
            values[y][(x + t) % SIZE] += 1.2
    values = normalise(values)
    return ramp((0x26, 0x2a, 0x32), (0x5c, 0x64, 0x70)), quantise(values, rng, spread=2.6, dither=0.2)


def marble(seed):
    """Grey marble: soft veins of turbulent noise, a few darker ones."""
    rng = random.Random(seed)
    turb = fractal(rng, 2, 4)
    turb2 = fractal(rng, 4, 3)
    cloud = normalise(fractal(rng, 2, 3))
    values = grid()
    for y in range(SIZE):
        for x in range(SIZE):
            # diagonal stripes with whole periods per tile, bent by the noise
            a = 2 * math.pi * (x + y) / SIZE
            v1 = abs(math.sin(a + 1.8 * turb[y][x]))
            v2 = abs(math.sin(2 * a + 1.0 + 1.6 * turb2[y][x]))
            vein = (1.0 - v1) ** 4 + 0.35 * (1.0 - v2) ** 8
            values[y][x] = 0.9 * cloud[y][x] - 1.6 * vein
    values = normalise(values)
    return ramp((0x44, 0x48, 0x4e), (0x9c, 0xa2, 0xa8)), quantise(values, rng, spread=2.4, dither=0.15)


PICTURES = (
    ("Felt", lambda: felt((0x00, 0x6A, 0x2A), 1994)),
    ("FeltBlue", lambda: felt((0x14, 0x3C, 0x7C), 1995)),
    ("FeltRed", lambda: felt((0x82, 0x1C, 0x22), 1996)),
    ("Wood", lambda: wood(1997)),
    ("Linen", lambda: linen(1998)),
    ("Slate", lambda: slate(1999)),
    ("Marble", lambda: marble(2000)),
)


def main():
    args = sys.argv[1:]
    preview = "--preview" in args
    if preview:
        args.remove("--preview")
    if len(args) != 1:
        sys.exit(__doc__)
    out = args[0]
    os.makedirs(out, exist_ok=True)
    for name, make in PICTURES:
        palette, pixels = make()
        write_ilbm(os.path.join(out, name + ".iff"), SIZE, SIZE, palette, pixels, (1, 1))
        if preview:
            from PIL import Image
            tile = Image.new("RGB", (SIZE, SIZE))
            tile.putdata([palette[i] for i in pixels])
            img = Image.new("RGB", (3 * SIZE, 3 * SIZE))
            for y in range(3):
                for x in range(3):
                    img.paste(tile, (x * SIZE, y * SIZE))
            img.save(os.path.join(out, name + ".png"))


if __name__ == "__main__":
    main()
