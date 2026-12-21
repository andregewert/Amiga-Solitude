#!/usr/bin/env python3
"""Writes the program icon bin/Solitude.info.

The default is the icon by Martin "Mason" Merz (masonicons/Solitude/
Solitude.info, a GlowIcon with a planar picture for older systems, used
with his kind permission): its pictures are kept, its tool types are
replaced by ours. --classic writes our own classic icon instead.

The classic motif "cards" is a fan of three cards in the four colours of
the Workbench palette (grey, black, white, blue): a card back and two
faces, the front one an ace of spades. Only the classic style is written,
so the motif is registered without GlowIcons and NewIcons pictures.

Either way the tool types are written disabled, so the icon shows what
can be set.

Usage: tools/mkicon.py [path without .info] [--classic] [--preview file.png]
       (default: bin/Solitude; --preview shows the classic icon)
"""
import os
import struct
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
    "(SOLVABLE=NO)",
    "(BACK=1)",
    "(BACKDROP=Felt)",
    "(LEFT=0)",
    "(TOP=0)",
    "(WIDTH=480)",
    "(HEIGHT=360)",
    "(OPTIONS.Klondike=1,1,1,1)",
)


# the icons by Martin "Mason" Merz: package drawer and program
MASON = os.path.join(ROOT, "masonicons")
MASON_DRAWER = os.path.join(MASON, "Solitude.info")
MASON_PROGRAM = os.path.join(MASON, "Solitude", "Solitude.info")


def bstr(text):
    """A string of a DiskObject: length with the 0, the text, the 0."""
    b = text.encode("latin-1") + b"\0"
    return struct.pack(">I", len(b)) + b


def with_tooltypes(data, tooltypes):
    """A copy of an icon file (DiskObject, its pictures, then maybe the
    FORM ICON of a GlowIcon) with other tool types.

    The parts are in the order icon.library writes them: the DiskObject,
    DrawerData, first and second picture, default tool, tool types,
    DrawerData2 (OS 2.0+ drawers), then the FORM ICON."""
    obj = bytearray(data[:78])
    select = struct.unpack(">I", data[22:26])[0]          # gg_SelectRender
    deftool, oldtt, _, _, drawer = struct.unpack(">IIiiI", data[50:70])
    p = 78 + (56 if drawer else 0)

    def image(p):
        _, _, w, h, depth, planes = struct.unpack(">hhhhhI", data[p:p + 14])
        return p + 20 + ((w + 15) // 16 * 2 * h * depth if planes else 0)

    p = image(p)
    if select:
        p = image(p)
    head = data[78:p]
    tool = b""
    if deftool:
        n = struct.unpack(">I", data[p:p + 4])[0]
        tool = data[p:p + 4 + n]
        p += 4 + n
    if oldtt:
        count = struct.unpack(">I", data[p:p + 4])[0] // 4 - 1
        p += 4
        for _ in range(count):
            p += 4 + struct.unpack(">I", data[p:p + 4])[0]
    rest = data[p:]                         # DrawerData2 and FORM ICON
    tt = b""
    if tooltypes:
        tt = struct.pack(">I", 4 * (len(tooltypes) + 1)) + b"".join(bstr(t) for t in tooltypes)
    struct.pack_into(">I", obj, 54, 1 if tooltypes else 0)  # do_ToolTypes: only "present"
    return bytes(obj) + head + tool + tt + rest


def write_mason(path, tooltypes):
    """path + '.info': Mason's program icon with these tool types."""
    with open(MASON_PROGRAM, "rb") as f:
        data = f.read()
    os.makedirs(os.path.dirname(path) or ".", exist_ok=True)
    with open(path + ".info", "wb") as f:
        f.write(with_tooltypes(data, tooltypes))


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
    classic = "--classic" in args
    if classic:
        args.remove("--classic")
    path = args[0] if args else os.path.join(ROOT, "bin", "Solitude")
    if classic:
        write_icon(path, "Classic", "cards", WBTOOL, tooltypes=TOOLTYPES, stack=32768)
    else:
        write_mason(path, TOOLTYPES)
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
