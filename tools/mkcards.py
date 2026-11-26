#!/usr/bin/env python3
"""Draws the card sets of Amiga-Solitaire (bin/Cards/*.iff).

A card set is one IFF ILBM picture with a fixed grid of 13 columns and
5 rows; the size of one card is the picture size divided by the grid:

  rows 0-3   clubs, diamonds, hearts, spades; columns ace, 2 ... 10, J, Q, K
  row 4      0 card back, 1 empty pile, 2 foundation, 3 stock (redeal),
             4 stock (no redeal left), 5-12 unused

Colour 0 is the transparent colour (BMHD masking "transparent colour"):
the rounded corners and everything around the markers of row 4. The
game builds its mask from it, so the table shows through there.

Everything is drawn here (own pixel font, suits as implicit shapes), the
ILBM files are written with an own encoder (ByteRun1), so no Python
packages are needed. With Pillow installed, --preview also writes PNG
previews (pixel aspect applied) next to the pictures.

Sets: HiRes (40x56, square pixels), LoRes (40x28, for screens with
pixels of half height such as 640x256) and Large (64x90, high
resolution RTG screens: font and corners at twice the size, smooth
suit symbols). Further sizes are one line in SETS below.

Usage: tools/mkcards.py [outdir] [--preview]   (default: bin/Cards)
"""
import os
import struct
import sys

# --- ILBM -------------------------------------------------------------------


def byterun1(row):
    """Compress one plane row with ByteRun1 (PackBits)."""
    out = bytearray()
    i, n = 0, len(row)
    while i < n:
        j = i
        while j + 1 < n and row[j + 1] == row[i] and j - i < 127:
            j += 1
        if j - i + 1 >= 3:
            out += bytes([257 - (j - i + 1), row[i]])
            i = j + 1
            continue
        start = i
        while i < n and i - start < 128:
            if i + 2 < n and row[i] == row[i + 1] == row[i + 2]:
                break
            i += 1
        out += bytes([i - start - 1]) + bytes(row[start:i])
    return bytes(out)


def chunk(cid, data):
    return cid + struct.pack(">I", len(data)) + data + (b"\0" if len(data) & 1 else b"")


def write_ilbm(path, w, h, palette, pixels, aspect, transparent=None):
    """Write an IFF ILBM picture; aspect: (x, y) pixel aspect for BMHD."""
    planes = max(1, (len(palette) - 1).bit_length())
    pal = list(palette) + [(0, 0, 0)] * ((1 << planes) - len(palette))
    rowbytes = (w + 15) // 16 * 2
    body = bytearray()
    for y in range(h):
        row = pixels[y * w:(y + 1) * w]
        for p in range(planes):
            plane = bytearray(rowbytes)
            for x, c in enumerate(row):
                if (c >> p) & 1:
                    plane[x >> 3] |= 0x80 >> (x & 7)
            body += byterun1(plane)
    masking = 2 if transparent is not None else 0
    bmhd = struct.pack(">HHhhBBBBHBBhh", w, h, 0, 0, planes, masking, 1, 0,
                       transparent or 0, aspect[0], aspect[1], 640, 256 if aspect[1] > aspect[0] else 512)
    cmap = b"".join(bytes(c) for c in pal)
    form = b"ILBM" + chunk(b"BMHD", bmhd) + chunk(b"CMAP", cmap) + chunk(b"BODY", bytes(body))
    with open(path, "wb") as f:
        f.write(chunk(b"FORM", form))


# --- palette ----------------------------------------------------------------

KEY, WHITE, BLACK, RED, BLUE, LBLUE, GREY, GOLD = range(8)
PALETTE = [
    (255, 0, 255),      # transparent
    (255, 255, 255),
    (0, 0, 0),
    (204, 0, 0),
    (0, 34, 136),       # card back
    (85, 136, 221),     # card back pattern
    (170, 187, 170),    # markers of row 4, frame of court cards
    (221, 170, 34),     # court cards
]

# --- pixel font (5x7, "10" is 7 wide) ----------------------------------------

FONT = {
    "A": [" ### ", "#   #", "#   #", "#####", "#   #", "#   #", "#   #"],
    "2": [" ### ", "#   #", "    #", "   # ", "  #  ", " #   ", "#####"],
    "3": ["#####", "   # ", "  #  ", "   # ", "    #", "#   #", " ### "],
    "4": ["   # ", "  ## ", " # # ", "#  # ", "#####", "   # ", "   # "],
    "5": ["#####", "#    ", "#### ", "    #", "    #", "#   #", " ### "],
    "6": ["  ## ", " #   ", "#    ", "#### ", "#   #", "#   #", " ### "],
    "7": ["#####", "    #", "   # ", "  #  ", " #   ", " #   ", " #   "],
    "8": [" ### ", "#   #", "#   #", " ### ", "#   #", "#   #", " ### "],
    "9": [" ### ", "#   #", "#   #", " ####", "    #", "   # ", " ##  "],
    "10": [" #  ## ", "## #  #", " # #  #", " # #  #", " # #  #", " # #  #", "### ## "],
    "J": ["  ###", "   # ", "   # ", "   # ", "   # ", "#  # ", " ##  "],
    "Q": [" ### ", "#   #", "#   #", "#   #", "# # #", "#  # ", " ## #"],
    "K": ["#   #", "#  # ", "# #  ", "##   ", "# #  ", "#  # ", "#   #"],
}
RANKS = ["A", "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K"]

# small suit symbols of the corner index: 5x5 (square pixels), 5x3 (half height)
SMALL = {
    5: {
        "c": ["  #  ", " ### ", "#####", "# # #", "  #  "],
        "d": ["  #  ", " ### ", "#####", " ### ", "  #  "],
        "h": [" # # ", "#####", "#####", " ### ", "  #  "],
        "s": ["  #  ", " ### ", "#####", "# # #", " ### "],
    },
    3: {
        "c": [" ### ", "#####", " ### "],
        "d": ["  #  ", "#####", "  #  "],
        "h": ["## ##", "#####", "  #  "],
        "s": ["  #  ", "#####", " ### "],
    },
}
SUITS = "cdhs"                  # order of the rows
SUIT_COLOUR = {"c": BLACK, "d": RED, "h": RED, "s": BLACK}


# --- suits as implicit shapes in the unit square (y down) -------------------

def _circle(x, y, cx, cy, r):
    return (x - cx) ** 2 + (y - cy) ** 2 <= r * r


def _triangle(x, y, a, b, c):
    def side(p, q):
        return (q[0] - p[0]) * (y - p[1]) - (q[1] - p[1]) * (x - p[0])
    d1, d2, d3 = side(a, b), side(b, c), side(c, a)
    return not ((d1 < 0 or d2 < 0 or d3 < 0) and (d1 > 0 or d2 > 0 or d3 > 0))


def inside(suit, x, y):
    """True if (x, y) in [0,1]^2 lies inside the suit symbol."""
    if suit == "d":
        return abs(x - 0.5) / 0.40 + abs(y - 0.5) / 0.5 <= 1
    if suit == "h":
        return (_circle(x, y, 0.28, 0.30, 0.25) or _circle(x, y, 0.72, 0.30, 0.25) or
                _triangle(x, y, (0.04, 0.40), (0.96, 0.40), (0.5, 0.98)))
    if suit == "s":
        return (_circle(x, y, 0.28, 0.58, 0.23) or _circle(x, y, 0.72, 0.58, 0.23) or
                _triangle(x, y, (0.06, 0.50), (0.94, 0.50), (0.5, 0.02)) or
                _triangle(x, y, (0.5, 0.60), (0.30, 1.0), (0.70, 1.0)))
    if suit == "c":
        return (_circle(x, y, 0.50, 0.25, 0.22) or _circle(x, y, 0.25, 0.58, 0.22) or
                _circle(x, y, 0.75, 0.58, 0.22) or _circle(x, y, 0.5, 0.5, 0.12) or
                _triangle(x, y, (0.5, 0.50), (0.30, 1.0), (0.70, 1.0)))
    return False


# --- drawing ----------------------------------------------------------------

class Sheet:
    """The picture of one card set, colour indices row by row."""

    def __init__(self, cw, ch, k=1):
        self.cw, self.ch, self.k = cw, ch, k
        self.w, self.h = cw * 13, ch * 5
        self.px = [KEY] * (self.w * self.h)

    def put(self, x, y, c):
        if 0 <= x < self.w and 0 <= y < self.h:
            self.px[y * self.w + x] = c

    def rect(self, x0, y0, x1, y1, c):
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                self.put(x, y, c)

    def bitmap(self, x0, y0, rows, c, flip=False):
        """Pixel bitmap, each pixel k x k (the scale of the set)."""
        k = self.k
        h, w = len(rows), len(rows[0])
        for y, row in enumerate(rows):
            for x, ch in enumerate(row):
                if ch == "#":
                    px, py = (w - 1 - x, h - 1 - y) if flip else (x, y)
                    self.rect(x0 + px * k, y0 + py * k, x0 + px * k + k - 1, y0 + py * k + k - 1, c)

    def shape(self, suit, x0, y0, w, h, c, flip=False):
        """Suit symbol of w x h pixels, 4x4 supersampled; flip: upside down."""
        for y in range(h):
            for x in range(w):
                hits = sum(inside(suit, (x + (i + 0.5) / 4) / w,
                                  (1 - (y + (j + 0.5) / 4) / h) if flip else (y + (j + 0.5) / 4) / h)
                           for i in range(4) for j in range(4))
                if hits >= 8:
                    self.put(x0 + x, y0 + y, c)

    # top left corner of the bigger sets: T transparent, B border, " " inside
    CORNER = ["TTTB", "TBB ", "TB  ", "B   "]

    def frame(self, x0, y0, fill, border):
        """Card outline with rounded corners (corners stay transparent)."""
        cw, ch = self.cw, self.ch
        x1, y1 = x0 + cw - 1, y0 + ch - 1
        if self.k > 1:
            if fill is not None:
                self.rect(x0 + 1, y0 + 1, x1 - 1, y1 - 1, fill)
            for x in range(x0, x1 + 1):
                self.put(x, y0, border)
                self.put(x, y1, border)
            for y in range(y0, y1 + 1):
                self.put(x0, y, border)
                self.put(x1, y, border)
            for dy, row in enumerate(self.CORNER):
                for dx, t in enumerate(row):
                    for x, y in ((x0 + dx, y0 + dy), (x1 - dx, y0 + dy), (x0 + dx, y1 - dy), (x1 - dx, y1 - dy)):
                        if t == "T":
                            self.put(x, y, KEY)
                        elif t == "B":
                            self.put(x, y, border)
            return
        if fill is not None:
            self.rect(x0 + 1, y0 + 1, x1 - 1, y1 - 1, fill)
        for x in range(x0 + 2, x1 - 1):
            self.put(x, y0, border)
            self.put(x, y1, border)
        for y in range(y0 + 2, y1 - 1):
            self.put(x0, y, border)
            self.put(x1, y, border)
        for cx, cy, dx, dy in ((x0, y0, 1, 1), (x1, y0, -1, 1), (x0, y1, 1, -1), (x1, y1, -1, -1)):
            self.put(cx + dx, cy + dy, border)
            if fill is None:
                continue
            self.put(cx + dx, cy, border)       # the corner itself stays transparent
            self.put(cx, cy + dy, border)


def draw_face(s, col, row, suit, rank, big):
    """big: (width, height, frame margin x, frame margin y) of the centre symbol"""
    cw, ch, k = s.cw, s.ch, s.k
    x0, y0 = col * cw, row * ch
    half = ch < cw                  # pixels of half height
    colour = SUIT_COLOUR[suit]
    s.frame(x0, y0, WHITE, BLACK)
    glyph = FONT[rank]
    gw = len(glyph[0]) * k
    m, gy = 3 * k, 2 * k
    sy = gy + 8 * k
    s.bitmap(x0 + m, y0 + gy, glyph, colour)
    # the same index upside down in the opposite corner
    s.bitmap(x0 + cw - m - gw, y0 + ch - gy - 7 * k, glyph, colour, flip=True)
    if k == 1:
        small = SMALL[3 if half else 5][suit]
        s.bitmap(x0 + m, y0 + sy, small, colour)
        s.bitmap(x0 + cw - m - 5, y0 + ch - sy - len(small), small, colour, flip=True)
    else:
        n = 5 * k
        s.shape(suit, x0 + m, y0 + sy, n, n, colour)
        s.shape(suit, x0 + cw - m - n, y0 + ch - sy - n, n, n, colour, flip=True)
    # centre: big symbol, court cards in a gold frame
    bw, bh, mx, my = big
    bx = x0 + (cw - bw) // 2 + (1 if k == 1 else 0)
    by = y0 + (ch - bh) // 2
    if rank in ("J", "Q", "K"):
        fx0, fy0 = bx - mx, by - my
        fx1, fy1 = bx + bw - 1 + mx, by + bh - 1 + my
        s.rect(fx0, fy0, fx1, fy1, GOLD)
        for x in range(fx0, fx1 + 1):
            s.put(x, fy0, BLACK)
            s.put(x, fy1, BLACK)
        for y in range(fy0, fy1 + 1):
            s.put(fx0, y, BLACK)
            s.put(fx1, y, BLACK)
    s.shape(suit, bx, by, bw, bh, colour)


def draw_back(s, col, row):
    cw, ch, k = s.cw, s.ch, s.k
    x0, y0 = col * cw, row * ch
    half = ch < cw
    s.frame(x0, y0, WHITE, BLACK)
    mx, my = 3 * k, (2 if half else 3) * k
    step = 6 if k == 1 else 8
    s.rect(x0 + mx, y0 + my, x0 + cw - 1 - mx, y0 + ch - 1 - my, BLUE)
    for y in range(y0 + my, y0 + ch - my):
        for x in range(x0 + mx, x0 + cw - mx):
            yy = (y - y0) * (2 if half else 1)
            if (x - x0 + yy) % step == 0 or (x - x0 - yy) % step == 0:
                s.put(x, y, LBLUE)


def draw_marker(s, col, row, kind):
    cw, ch, k = s.cw, s.ch, s.k
    x0, y0 = col * cw, row * ch
    half = ch < cw
    s.frame(x0, y0, None, GREY)
    cx, cy = x0 + cw // 2, y0 + ch // 2
    if kind == "foundation":
        s.bitmap(cx - 2 * k - k // 2, cy - 3 * k - k // 2, FONT["A"], GREY)
    elif kind == "redeal":
        # a ring
        r = 8 * k
        for y in range(-r, r + 1):
            for x in range(-r, r + 1):
                d = x * x + (y * (2 if half else 1)) ** 2
                if (r - 2 * k) ** 2 <= d <= r * r:
                    s.put(cx + x, cy + y, GREY)
    elif kind == "empty":
        r = 7 * k
        for i in range(-r, r + 1):
            y = i // 2 if half else i
            for t in range(k):
                s.put(cx + i + t, cy + y, GREY)
                s.put(cx + i + t, cy - y, GREY)


def make_set(cw, ch, k, big):
    s = Sheet(cw, ch, k)
    for row, suit in enumerate(SUITS):
        for col, rank in enumerate(RANKS):
            draw_face(s, col, row, suit, rank, big)
    draw_back(s, 0, 4)
    draw_marker(s, 1, 4, "slot")
    draw_marker(s, 2, 4, "foundation")
    draw_marker(s, 3, 4, "redeal")
    draw_marker(s, 4, 4, "empty")
    return s


# name, card width, card height, pixel aspect (x, y) for BMHD, scale of
# font and corners, centre symbol (width, height, frame margins x and y)
SETS = [
    ("HiRes", 40, 56, (44, 44), 1, (18, 20, 3, 4)),
    ("LoRes", 40, 28, (22, 44), 1, (18, 9, 3, 2)),
    ("Large", 64, 90, (44, 44), 2, (24, 28, 3, 4)),
]


def preview(path, s, aspect):
    from PIL import Image
    img = Image.new("RGB", (s.w, s.h))
    img.putdata([PALETTE[c] if c else (0, 96, 32) for c in s.px])
    scale = 2
    yscale = scale * aspect[1] // aspect[0]
    img = img.resize((s.w * scale, s.h * yscale), Image.NEAREST)
    img.save(path)


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    out = args[0] if args else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "bin", "Cards")
    os.makedirs(out, exist_ok=True)
    for name, cw, ch, aspect, k, big in SETS:
        s = make_set(cw, ch, k, big)
        write_ilbm(os.path.join(out, name + ".iff"), s.w, s.h, PALETTE, s.px, aspect, transparent=KEY)
        if "--preview" in sys.argv:
            preview(os.path.join(out, name + ".png"), s, aspect)


if __name__ == "__main__":
    main()
