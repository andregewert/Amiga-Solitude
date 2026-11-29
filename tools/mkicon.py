#!/usr/bin/env python3
"""Writes the program icon bin/Solitude.info (classic Workbench icon).

The motif "cards" is a fan of three cards in the four colours of the
Workbench palette (grey, black, white, blue): a card back and two faces,
the front one an ace of spades. Only the classic style is written, so
the motif is registered without GlowIcons and NewIcons pictures. The
tool types are written disabled, so the icon shows what can be set.

Usage: tools/mkicon.py [path without .info] [--preview file.png]
       (default: bin/Solitude)
"""
import os
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.insert(0, os.path.join(ROOT, "amiga-devkit", "tools"))
import amigaicons  # noqa: E402
from amigaicons import WBTOOL, Canvas, register, write_icon  # noqa: E402

# every tool type with its default (or an example where there is none),
# disabled by the brackets: the icon of the archive shows what can be set
TOOLTYPES = (
    "(GAME=Klondike)",
    "(CARDS=HiRes)",
    "(PUBSCREEN=Workbench)",
    "(TABLECOLOR=006A2A)",
    "(SELECTCOLOR=0090FF)",
    "(AUTOPLAY=YES)",
    "(ANIMATEMOVES=YES)",
    "(ANIMATION=YES)",
    "(SOUND=NO)",
    "(BACK=1)",
    "(LEFT=0)",
    "(TOP=0)",
    "(WIDTH=480)",
    "(HEIGHT=360)",
    "(OPTIONS.Klondike=1,1,1,1)",
)


GREY, BLACK, WHITE, BLUE = range(4)
CW, CH = 15, 21             # one card

SPADE = [
    "    #    ",
    "   ###   ",
    "  #####  ",
    " ####### ",
    "#########",
    "#########",
    " ## # ## ",
    "    #    ",
    "   ###   ",
]
ACE = [" # ", "# #", "###", "# #", "# #"]
KING = ["# #", "## ", "#  ", "## ", "# #"]


def card(c, x0, y0, fill):
    """One card with a black outline and cut corners."""
    x1, y1 = x0 + CW - 1, y0 + CH - 1
    c.rect(x0, y0, x1, y1, fill)
    c.rect(x0 + 1, y0, x1 - 1, y0, BLACK)
    c.rect(x0 + 1, y1, x1 - 1, y1, BLACK)
    c.rect(x0, y0 + 1, x0, y1 - 1, BLACK)
    c.rect(x1, y0 + 1, x1, y1 - 1, BLACK)
    for x, y in ((x0, y0), (x1, y0), (x0, y1), (x1, y1)):
        c.p[y][x] = GREY


def bitmap(c, x0, y0, rows, colour):
    for y, row in enumerate(rows):
        for x, ch in enumerate(row):
            if ch == "#":
                c.p[y0 + y][x0 + x] = colour


def pic_cards():
    """The classic picture: card back, a king, the ace of spades in front."""
    c = Canvas(40, 26)
    card(c, 2, 1, BLUE)
    for y in range(3, CH - 1, 2):                   # pattern of the back
        for x in range(4 + (y // 2) % 2, 2 + CW - 2, 2):
            c.p[y][x] = WHITE
    card(c, 11, 3, WHITE)
    bitmap(c, 13, 5, KING, BLACK)                   # only its corner shows
    card(c, 21, 4, WHITE)
    bitmap(c, 23, 6, ACE, BLACK)
    bitmap(c, 24, 11, SPADE, BLACK)
    return c


def main():
    register("cards", pic_cards, None, None)
    args = sys.argv[1:]
    out = None
    if "--preview" in args:
        i = args.index("--preview")
        out = args[i + 1]
        del args[i:i + 2]
    path = args[0] if args else os.path.join(ROOT, "bin", "Solitude")
    write_icon(path, "Classic", "cards", WBTOOL, tooltypes=TOOLTYPES, stack=32768)
    if out:
        from PIL import Image
        pic = pic_cards()
        img = Image.new("RGB", (2 * pic.w + 6, pic.h))
        img.paste(amigaicons.WB_PEN[0], (0, 0, img.width, img.height))
        for sel in (0, 1):
            rgb = amigaicons.classic_rgb(pic, sel)
            for y in range(pic.h):
                for x in range(pic.w):
                    v = rgb.p[y][x]
                    if v is None:       # transparent: a backdrop pattern shows
                        v = (136, 153, 170) if (x // 2 + y // 2) % 2 else (119, 136, 153)
                    img.putpixel((sel * (pic.w + 6) + x, y), tuple(v))
        img.resize((img.width * 6, img.height * 6), Image.NEAREST).save(out)


if __name__ == "__main__":
    main()
