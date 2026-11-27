#!/usr/bin/env python3
"""Builds the card set "Classic" (cards/Classic.iff) from free vector cards.

Source: the public domain playing cards by Byron Knoll ("vector-playing-
cards", Google Code), from the maintained copy on GitHub
(notpeter/Vector-Playing-Cards, pinned to COMMIT below; public domain,
optionally WTFPL). The 52 SVGs are downloaded once into build/knoll/.

Each card is rendered with rsvg-convert at four times the size and scaled
down with Pillow (Lanczos), so thin lines stay smooth. The artwork's own
thin outline is cut away and the rest is scaled to IW x IH, centred on the
white card, so the corner indices keep some distance from the edge. The
outline and the rounded corners come from tools/mkcards.py (the same frame as the set
"Large"), as do the card back and the markers of row 4, so all cards share
one corner shape: cardset.c measures the corners on the first card only.

The colours are reduced to COLOURS (plus the transparent colour 0) without
dithering and written as an ILBM with tools/mkcards.py's encoder.

Needs rsvg-convert (librsvg) and Pillow.

Usage: tools/importcards.py [outdir] [--preview]   (default: cards)
"""
import os
import subprocess
import sys
import urllib.request

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mkcards  # noqa: E402

COMMIT = "861b338eb931d635c442b568071e3829e552f383"
URL = "https://raw.githubusercontent.com/notpeter/Vector-Playing-Cards/%s/cards-svg/%%s.svg" % COMMIT
NAME = "Classic"
CW, CH = 80, 116            # the artwork is 1 : 1.452
IW, IH = 76, 109            # the artwork inside the card (padding)
CUT = 3                     # outline of the artwork at 4x size, cut away
RADIUS = 12                 # its corner radius at 4x size
K = 2                       # scale of mkcards' frame, back and markers
COLOURS = 255               # colours of the cards besides the transparent one
SUPERSAMPLE = 4

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
CACHE = os.path.join(ROOT, "build", "knoll")


def svg_path(suit, rank):
    """Download the SVG of one card unless it is cached; return its path."""
    name = rank + suit.upper()
    path = os.path.join(CACHE, name + ".svg")
    if not os.path.exists(path):
        os.makedirs(CACHE, exist_ok=True)
        req = urllib.request.Request(URL % name, headers={"User-Agent": "importcards.py"})
        with urllib.request.urlopen(req) as r:
            data = r.read()
        with open(path + ".part", "wb") as f:
            f.write(data)
        os.replace(path + ".part", path)
    return path


def render(svg):
    """Render one SVG to an RGB card of CW x CH pixels (white around the artwork)."""
    png = os.path.join(CACHE, os.path.basename(svg)[:-4] + ".png")
    subprocess.run(["rsvg-convert", "-w", str(CW * SUPERSAMPLE), "-h", str(CH * SUPERSAMPLE),
                    "--keep-aspect-ratio", "-o", png, svg], check=True)
    rgba = Image.open(png).convert("RGBA")
    big = Image.new("RGB", rgba.size, (255, 255, 255))
    big.paste(rgba, mask=rgba.getchannel("A"))
    w, h = big.size
    big = big.crop((CUT, CUT, w - CUT, h - CUT))
    # the rounded corners of the outline reach further in than CUT
    w, h = big.size
    r = RADIUS - CUT
    px = big.load()
    for y in range(r):
        for x in range(r):
            if (r - x) ** 2 + (r - y) ** 2 > (r - 1) ** 2:
                for xx, yy in ((x, y), (w - 1 - x, y), (x, h - 1 - y), (w - 1 - x, h - 1 - y)):
                    px[xx, yy] = (255, 255, 255)
    card = Image.new("RGB", (CW, CH), (255, 255, 255))
    card.paste(big.resize((IW, IH), Image.LANCZOS), ((CW - IW) // 2, (CH - IH) // 2))
    return card


def make_sheet():
    """The sheet: RGB tuples for the faces, mkcards colour indices elsewhere."""
    s = mkcards.Sheet(CW, CH, K)
    for row, suit in enumerate(mkcards.SUITS):
        for col, rank in enumerate(mkcards.RANKS):
            img = render(svg_path(suit, rank))
            x0, y0 = col * CW, row * CH
            for y in range(CH):
                for x in range(CW):
                    s.put(x0 + x, y0 + y, img.getpixel((x, y)))
            s.frame(x0, y0, None, mkcards.BLACK)
    mkcards.draw_back(s, 0, 4)
    mkcards.draw_marker(s, 1, 4, "slot")
    mkcards.draw_marker(s, 2, 4, "foundation")
    mkcards.draw_marker(s, 3, 4, "redeal")
    mkcards.draw_marker(s, 4, 4, "empty")
    return s


def quantize(s):
    """Reduce the sheet to colour 0 (transparent) plus COLOURS colours."""
    rgb = [mkcards.PALETTE[p] if isinstance(p, int) else p for p in s.px]
    img = Image.new("RGB", (s.w, s.h))
    # the transparent pixels must not take part in the palette
    img.putdata([(255, 255, 255) if p == mkcards.KEY else c for p, c in zip(s.px, rgb)])
    q = img.quantize(COLOURS, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    pal = q.getpalette()[:3 * COLOURS]
    palette = [mkcards.PALETTE[mkcards.KEY]] + [tuple(pal[i:i + 3]) for i in range(0, len(pal), 3)]
    pixels = [0 if p == mkcards.KEY else i + 1 for p, i in zip(s.px, q.getdata())]
    return palette, pixels


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    out = args[0] if args else os.path.join(ROOT, "cards")
    os.makedirs(out, exist_ok=True)
    s = make_sheet()
    palette, pixels = quantize(s)
    mkcards.write_ilbm(os.path.join(out, NAME + ".iff"), s.w, s.h, palette, pixels, (44, 44),
                       transparent=mkcards.KEY)
    if "--preview" in sys.argv:
        img = Image.new("RGB", (s.w, s.h))
        img.putdata([palette[p] if p else (0, 96, 32) for p in pixels])
        img.save(os.path.join(out, NAME + ".png"))


if __name__ == "__main__":
    main()
