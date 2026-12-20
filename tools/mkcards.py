#!/usr/bin/env python3
"""Draws the card sets of Solitude (bin/Cards/*.iff).

A card set is one IFF ILBM picture with a fixed grid of 13 columns and
5 rows; the size of one card is the picture size divided by the grid:

  rows 0-3   clubs, diamonds, hearts, spades; columns ace, 2 ... 10, J, Q, K
  row 4      0 card back, 1 empty pile, 2 foundation, 3 stock (redeal),
             4 stock (no redeal left), 5-12 unused

Colour 0 is the transparent colour (BMHD masking "transparent colour"):
the rounded corners and everything around the markers of row 4. The
game builds its mask from it, so the table shows through there.

Everything is drawn here, the ILBM files are written with an own encoder
(ByteRun1), so no Python packages are needed. With Pillow installed,
--preview also writes PNG previews (pixel aspect applied) next to the
pictures.

The suits are polygons (a heart curve, Bezier sides and circles) and are
rendered with antialiasing: coverage from 8x8 samples, blended with the
paper in LEVELS steps, so the palette stays small. The big sets draw
their digits the same way, as round strokes. The corner index of the
small sets is set pixel by pixel (pixel font, SMALL), since smoothing
blurs symbols of 5 to 9 pixels; LoRes shows the rank only.

Sets: HiRes (40x56, square pixels), LoRes (40x28, for screens with
pixels of half height such as 640x256) and Large (64x90, high
resolution RTG screens). Further sizes are one line in SETS below.
HiRes4 and LoRes4 are HiRes and LoRes in the four Workbench colours
(FOUR_SETS, see use_four_colours()).

Usage: tools/mkcards.py [outdir] [--preview]   (default: bin/Cards)
"""
import math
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


# --- colours ----------------------------------------------------------------
# The sheet holds RGB tuples; write_sheet() builds the palette from the
# colours used, with the transparent colour first (index 0). Antialiased
# edges blend ink and paper in LEVELS steps, which keeps the palette small
# (each pair of ink and paper adds LEVELS - 1 colours).

KEY = (255, 0, 255)         # transparent
WHITE = (255, 255, 255)
BLACK = (0, 0, 0)
RED = (204, 0, 0)
BLUE = (0, 34, 136)         # card back
LBLUE = (85, 136, 221)      # card back pattern
GREY = (170, 187, 170)      # markers of row 4
GOLD = (221, 170, 34)       # court cards
LEVELS = 4

# --- pixel font (5x7, "10" is 7 wide) of the small sets ----------------------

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

# suit symbols of the corner index of HiRes, set pixel by pixel (LoRes has
# none: with pixels of half height they would be too flat to read)
SMALL = {
    "c": ["  ###  ", " ##### ", " ##### ", "  ###  ", "### ###", "#######", "### ###", "   #   ", "  ###  "],
    "d": ["   #   ", "  ###  ", "  ###  ", " ##### ", "  ###  ", "  ###  ", "   #   "],
    "h": [" ## ## ", "#######", "#######", "#######", " ##### ", "  ###  ", "   #   "],
    "s": ["   #   ", "  ###  ", " ##### ", "#######", "#######", "## # ##", "  ###  "],
}
SUITS = "cdhs"                  # order of the rows
SUIT_COLOUR = {"c": BLACK, "d": RED, "h": RED, "s": BLACK}
HOLLOW = ""                     # suits drawn as outlines (four-colour sets)

# outlines of the corner suits of HiRes where outline() of SMALL leaves
# too little inside (four-colour sets)
SMALL_HOLLOW = {
    "d": ["   #   ", "  # #  ", " #   # ", "#     #", " #   # ", "  # #  ", "   #   "],
}

# --- four-colour sets ---------------------------------------------------------
# For Workbench screens with four colours: only the default Workbench
# palette (grey, black, white, blue), so the datatype maps every colour to
# a pen exactly. Clubs and spades are black; hearts and diamonds are thick
# blue outlines with white inside; the ranks have the colour of their suit. No antialiasing (LEVELS 1),
# court cards in a grey frame, markers white (the table is grey there).

WB_GREY = (170, 170, 170)
WB_BLUE = (102, 136, 187)
FOUR_BACKS = [
    ("lattice", WB_BLUE, WHITE),
    ("lattice", BLACK, WB_GREY),
    ("checks", WB_BLUE, WB_GREY),
    ("diamonds", BLACK, WB_BLUE),
    ("stripes", WB_GREY, WHITE),
    ("frame", WB_BLUE, WHITE),
]


def use_four_colours():
    """Switch the drawing to the four-colour scheme (for the sets after it)."""
    global SUIT_COLOUR, HOLLOW, GOLD, GREY, BACKS, LEVELS
    SUIT_COLOUR = {"c": BLACK, "d": WB_BLUE, "h": WB_BLUE, "s": BLACK}
    HOLLOW = "dh"
    GOLD = WB_GREY
    GREY = WHITE
    BACKS = FOUR_BACKS
    LEVELS = 1


def outline(mask, tx, ty):
    """The edge of a mask (rows of bools): set pixels with an unset pixel
    (or the border) within tx columns or ty rows. Returns rows of 0 (off),
    1 (edge) and 2 (inside)."""
    h, w = len(mask), len(mask[0])
    out = []
    for y in range(h):
        row = []
        for x in range(w):
            if not mask[y][x]:
                row.append(0)
                continue
            edge = False
            for dy in range(-ty, ty + 1):
                for dx in range(-tx, tx + 1):
                    yy, xx = y + dy, x + dx
                    if not (0 <= yy < h and 0 <= xx < w) or not mask[yy][xx]:
                        edge = True
            row.append(1 if edge else 2)
        out.append(row)
    return out


# --- vector shapes: suits as polygons, digits as strokes ----------------------

def _bezier(p0, p1, p2, n=24):
    """Points of a quadratic Bezier curve without the first one."""
    return [((1 - t) ** 2 * p0[0] + 2 * (1 - t) * t * p1[0] + t * t * p2[0],
             (1 - t) ** 2 * p0[1] + 2 * (1 - t) * t * p1[1] + t * t * p2[1])
            for t in (i / n for i in range(1, n + 1))]


def _ellipse(cx, cy, rx, ry, a0=0.0, a1=360.0, n=None):
    """Points of an elliptic arc, angles in degrees (y down: 90 is below)."""
    n = n or max(8, int(abs(a1 - a0) / 6))
    return [(cx + rx * math.cos(math.radians(a0 + (a1 - a0) * i / n)),
             cy + ry * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]


def _heart():
    """The classic heart curve, 1.1 wide and 1 high, point down."""
    pts = []
    for i in range(240):
        t = 2 * math.pi * i / 240
        pts.append((16 * math.sin(t) ** 3,
                    -(13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t))))
    return pts


def _stem(top, bottom, half):
    """Stem of spade and club, its sides curving out towards the foot."""
    x, y = top
    left = [(x - 0.035, y)] + _bezier((x - 0.035, y), (x - 0.03, bottom - 0.06), (x - half, bottom))
    right = [(x + half, bottom)] + _bezier((x + half, bottom), (x + 0.03, bottom - 0.06), (x + 0.035, y))
    return left + right


def _suit_polygons():
    heart = _heart()
    hx0 = min(p[0] for p in heart)
    hy0 = min(p[1] for p in heart)
    hw = max(p[0] for p in heart) - hx0
    heart = [((x - hx0) / hw, (y - hy0) / hw) for x, y in heart]      # width 1
    hh = max(p[1] for p in heart)
    d = 0.14                    # how far the sides of the diamond curve in
    tips = [(0.39, 0.0), (0.78, 0.5), (0.39, 1.0), (0.0, 0.5)]
    diamond = []
    for a, b in zip(tips, tips[1:] + tips[:1]):
        m = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
        diamond += _bezier(a, (m[0] + (0.39 - m[0]) * d * 2, m[1] + (0.5 - m[1]) * d * 2), b)
    spade_body = [(x, hh - y) for x, y in heart]
    r = 0.25
    return {
        "h": [heart],
        "d": [diamond],
        "s": [spade_body, _stem((0.5, hh - 0.25), hh + 0.30, 0.20)],
        "c": [_ellipse(0.5, r, r, r), _ellipse(r, 0.6, r, r), _ellipse(1 - r, 0.6, r, r),
              _ellipse(0.5, 0.55, 0.15, 0.15), _stem((0.5, 0.6), 1.15, 0.19)],
    }


SUIT_POLYS = _suit_polygons()


def _glyphs():
    """Centre lines of the digits of the big sets; cap height 10."""
    L = lambda *p: list(p)      # noqa: E731  a polyline
    E = _ellipse
    return {
        "A": [L((0, 10), (3.5, 0), (7, 10)), L((1.5, 6.6), (5.5, 6.6))],
        "2": [E(3.5, 3.1, 3.1, 3.1, 195, 390)[:-1] + [(0.3, 10), (7, 10)]],
        "3": [E(3.4, 2.6, 2.7, 2.6, 205, 450), E(3.4, 7.4, 3.1, 2.6, 270, 515)],
        "4": [L((5.2, 10), (5.2, 0), (0, 7.2), (7, 7.2))],
        "5": [L((6.5, 0), (1.2, 0), (0.8, 4.6)) + E(3.6, 7.0, 3.2, 3.0, 215, 500)],
        "6": [E(3.6, 7.0, 3.1, 3.0), E(8.4, 7.0, 7.8, 7.4, 180, 238)],
        "7": [L((0, 0), (7, 0), (2.5, 10))],
        "8": [E(3.5, 2.5, 2.6, 2.5), E(3.5, 7.4, 3.1, 2.6)],
        "9": [E(3.4, 3.0, 3.1, 3.0), E(-1.4, 3.0, 7.8, 7.4, 0, 58)],
        "10": [L((0, 1.8), (2, 0), (2, 10)), E(7.4, 5.0, 2.8, 5.0)],
        "J": [L((5.6, 0), (5.6, 7.2)) + E(3.0, 7.2, 2.6, 2.8, 0, 165)],
        "Q": [E(3.7, 5.0, 3.7, 5.0), L((4.4, 7.0), (7.4, 10.4))],
        "K": [L((0.4, 0), (0.4, 10)), L((6.8, 0), (0.6, 6.4)), L((2.8, 4.2), (7, 10))],
    }


GLYPHS = _glyphs()


def _intervals(polys, v):
    """Union of the spans of all polygons on the horizontal line y = v."""
    spans = []
    for poly in polys:
        xs = []
        for (x0, y0), (x1, y1) in zip(poly, poly[1:] + poly[:1]):
            if (y0 <= v) != (y1 <= v):
                xs.append(x0 + (v - y0) * (x1 - x0) / (y1 - y0))
        xs.sort()
        spans += list(zip(xs[0::2], xs[1::2]))
    spans.sort()
    merged = []
    for a, b in spans:
        if merged and a <= merged[-1][1]:
            merged[-1][1] = max(merged[-1][1], b)
        else:
            merged.append([a, b])
    return merged


_cache = {}


def suit_coverage(suit, w, h, pa=1, ss=8):
    """Coverage (0..1) of the suit symbol fitted into w x h pixels.

    The symbol keeps its proportions; pa is the pixel height in pixel
    widths (2 for pixels of half height). Rows of floats, top to bottom.
    """
    key = ("suit", suit, w, h, pa)
    if key not in _cache:
        polys = SUIT_POLYS[suit]
        pts = [p for poly in polys for p in poly]
        bx0, by0 = min(p[0] for p in pts), min(p[1] for p in pts)
        bw, bh = max(p[0] for p in pts) - bx0, max(p[1] for p in pts) - by0
        s = min(w / bw, h * pa / bh)
        ox, oy = (w - bw * s) / 2, (h * pa - bh * s) / 2
        cov = [[0.0] * w for _ in range(h)]
        for y in range(h):
            for j in range(ss):
                spans = _intervals(polys, ((y + (j + 0.5) / ss) * pa - oy) / s + by0)
                for a, b in spans:
                    # subsample columns inside [a, b]
                    i0 = math.ceil(((a - bx0) * s + ox) * ss - 0.5)
                    i1 = math.floor(((b - bx0) * s + ox) * ss - 0.5)
                    for i in range(max(i0, 0), min(i1, w * ss - 1) + 1):
                        cov[y][i // ss] += 1
        n = ss * ss
        _cache[key] = [[c / n for c in row] for row in cov]
    return _cache[key]


def glyph_coverage(rank, height, weight=2.0, ss=6):
    """Coverage of a digit drawn with round strokes, height pixels high.

    Returns (width, rows). weight is the stroke width in units of the
    cap height 10.
    """
    key = ("glyph", rank, height, weight)
    if key not in _cache:
        segs = [(a, b) for line in GLYPHS[rank] for a, b in zip(line, line[1:])]
        xs = [p[0] for a, b in segs for p in (a, b)]
        x0 = min(xs)
        s = height / (10 + weight)
        w = math.ceil((max(xs) - x0 + weight) * s)
        r2 = (weight / 2) ** 2
        rows = []
        for y in range(height):
            row = []
            for x in range(w):
                hits = 0
                for j in range(ss):
                    v = (y + (j + 0.5) / ss) / s - weight / 2
                    for i in range(ss):
                        u = (x + (i + 0.5) / ss) / s - weight / 2 + x0
                        for (ax, ay), (bx, by) in segs:
                            dx, dy = bx - ax, by - ay
                            t = ((u - ax) * dx + (v - ay) * dy) / (dx * dx + dy * dy or 1)
                            t = 0 if t < 0 else 1 if t > 1 else t
                            if (ax + t * dx - u) ** 2 + (ay + t * dy - v) ** 2 <= r2:
                                hits += 1
                                break
                row.append(hits / (ss * ss))
            rows.append(row)
        _cache[key] = (w, rows)
    return _cache[key]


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

    def paint(self, x0, y0, cov, c, flip=False):
        """Blend colour c over the sheet with the coverage rows cov.

        The coverage is rounded to LEVELS steps; flip turns it upside down
        (rotated by 180 degrees, like the lower corner index).
        """
        h, w = len(cov), len(cov[0])
        for y in range(h):
            for x in range(w):
                a = round(cov[h - 1 - y][w - 1 - x] if flip else cov[y][x], 6)
                a = round(a * LEVELS) / LEVELS
                if a <= 0 or not (0 <= x0 + x < self.w and 0 <= y0 + y < self.h):
                    continue
                i = (y0 + y) * self.w + x0 + x
                base = self.px[i] if self.px[i] != KEY else WHITE
                self.px[i] = tuple(round(p * (1 - a) + q * a) for p, q in zip(base, c))

    def hollow(self, x0, y0, rows, c, flip=False):
        """Rows of outline() (0 off, 1 edge, 2 inside): edge in c, inside
        white; flip turns it by 180 degrees."""
        h, w = len(rows), len(rows[0])
        for y in range(h):
            for x in range(w):
                v = rows[h - 1 - y][w - 1 - x] if flip else rows[y][x]
                if v:
                    self.put(x0 + x, y0 + y, c if v == 1 else WHITE)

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
    pa = 2 if half else 1
    colour = SUIT_COLOUR[suit]
    s.frame(x0, y0, WHITE, BLACK)
    m, gy = 3 * k, 2 * k
    if k == 1:
        # small sets: pixel font and suits set pixel by pixel
        glyph = FONT[rank]
        gw, gh = len(glyph[0]), len(glyph)
        s.bitmap(x0 + m, y0 + gy, glyph, colour)
        s.bitmap(x0 + cw - m - gw, y0 + ch - gy - gh, glyph, colour, flip=True)
        if not half:
            small = SMALL_HOLLOW[suit] if suit in HOLLOW and suit in SMALL_HOLLOW else SMALL[suit]
            sw, sh = len(small[0]), len(small)
            sx, sy = m + (gw - sw) // 2, gy + gh + 1
            if suit in HOLLOW and suit not in SMALL_HOLLOW:
                rows = outline([[ch == "#" for ch in r] for r in small], 1, 1)
                s.hollow(x0 + sx, y0 + sy, rows, colour)
                s.hollow(x0 + cw - sx - sw, y0 + ch - sy - sh, rows, colour, flip=True)
            else:
                s.bitmap(x0 + sx, y0 + sy, small, colour)
                s.bitmap(x0 + cw - sx - sw, y0 + ch - sy - sh, small, colour, flip=True)
    else:
        # big sets: digits of round strokes, smooth suits
        gh = 7 * k
        gw, cov = glyph_coverage(rank, gh)
        s.paint(x0 + m, y0 + gy, cov, colour)
        s.paint(x0 + cw - m - gw, y0 + ch - gy - gh, cov, colour, flip=True)
        n = 6 * k
        sx, sy = m + (gw - n) // 2, gy + gh + k + 1
        cov = suit_coverage(suit, n, n)
        s.paint(x0 + sx, y0 + sy, cov, colour)
        s.paint(x0 + cw - sx - n, y0 + ch - sy - n, cov, colour, flip=True)
    # centre: big symbol, court cards in a gold frame
    bw, bh, mx, my = big
    bx = x0 + (cw - bw) // 2 + (1 if k == 1 else 0)
    by = y0 + (ch - bh) // 2
    if rank in ("J", "Q", "K"):
        if k == 1:
            # a narrower frame keeps clear of the corner suits
            bw, mx = bw - 2, min(mx, 2)
            bx = x0 + (cw - bw) // 2
        fx0, fy0 = bx - mx, by - my
        fx1, fy1 = bx + bw - 1 + mx, by + bh - 1 + my
        s.rect(fx0, fy0, fx1, fy1, GOLD)
        for x in range(fx0, fx1 + 1):
            s.put(x, fy0, BLACK)
            s.put(x, fy1, BLACK)
        for y in range(fy0, fy1 + 1):
            s.put(fx0, y, BLACK)
            s.put(fx1, y, BLACK)
    cov = suit_coverage(suit, bw, bh, pa)
    if suit in HOLLOW:
        # thick outline: two pixels wide, on LoRes one row high (half height)
        s.hollow(bx, by, outline([[c >= 0.5 for c in r] for r in cov], 2, 1 if half else 2), colour)
    else:
        s.paint(bx, by, cov, colour)


# card backs: the first lies in column 0 of row 4, the others in columns
# 5 to 12 (BACK_COLUMNS); cardset.c counts the filled ones
BACK_COLUMNS = [0, 5, 6, 7, 8, 9, 10, 11, 12]
BACKS = [
    # style, ground, pattern
    ("lattice", BLUE, LBLUE),
    ("lattice", (136, 0, 17), (221, 85, 85)),
    ("checks", (0, 85, 34), (51, 153, 68)),
    ("diamonds", (68, 17, 102), (153, 102, 204)),
    ("stripes", (51, 51, 68), (136, 136, 153)),
    ("frame", (17, 34, 85), GOLD),
]


def draw_back(s, col, row, style=0):
    """A card back: white edge, a patterned field (see BACKS)."""
    kind, ground, pattern = BACKS[style]
    cw, ch, k = s.cw, s.ch, s.k
    x0, y0 = col * cw, row * ch
    half = ch < cw
    s.frame(x0, y0, WHITE, BLACK)
    mx, my = 3 * k, (2 if half else 3) * k
    fx0, fy0, fx1, fy1 = x0 + mx, y0 + my, x0 + cw - 1 - mx, y0 + ch - 1 - my
    s.rect(fx0, fy0, fx1, fy1, ground)
    step = 6 if k == 1 else 8
    for y in range(fy0, fy1 + 1):
        for x in range(fx0, fx1 + 1):
            u = x - fx0
            v = (y - fy0) * (2 if half else 1)      # square pattern on LoRes too
            if kind == "lattice":
                on = (x - x0 + (y - y0) * (2 if half else 1)) % step == 0 or \
                     (x - x0 - (y - y0) * (2 if half else 1)) % step == 0
            elif kind == "checks":
                on = (u // (step // 2) + v // (step // 2)) % 2 == 0
            elif kind == "diamonds":
                on = ((u + v) // step + (u - v) // step) % 2 == 0     # a checkerboard turned by 45 degrees
            elif kind == "stripes":
                on = (u + v) % step < step // 2
            else:   # frame: a border and a diamond in the middle
                w, h = fx1 - fx0, (fy1 - fy0) * (2 if half else 1)
                inner = 2 * k
                edge = inner <= u <= w - inner and inner <= v <= h - inner and \
                    (u < inner + k or u > w - inner - k or v < inner + k or v > h - inner - k)
                cx, cy = w / 2, h / 2
                r = min(w, h) * 0.3
                on = edge or abs(u - cx) / r + abs(v - cy) / (r * 1.4) <= 1
            if on:
                s.put(x, y, pattern)


def draw_backs(s):
    """All backs of BACKS into their columns of row 4."""
    for i in range(len(BACKS)):
        draw_back(s, BACK_COLUMNS[i], 4, i)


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
    draw_backs(s)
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

# the same in the four colours of the Workbench (use_four_colours())
FOUR_SETS = [
    ("HiRes4", 40, 56, (44, 44), 1, (18, 20, 3, 4)),
    ("LoRes4", 40, 28, (22, 44), 1, (18, 9, 3, 2)),
]


def palette_of(s):
    """Palette (transparent colour first) and colour indices of a sheet."""
    palette = [KEY] + sorted(set(s.px) - {KEY})
    index = {c: i for i, c in enumerate(palette)}
    return palette, [index[c] for c in s.px]


def preview(path, s, aspect):
    from PIL import Image
    img = Image.new("RGB", (s.w, s.h))
    img.putdata([c if c != KEY else (0, 96, 32) for c in s.px])
    scale = 2
    yscale = scale * aspect[1] // aspect[0]
    img = img.resize((s.w * scale, s.h * yscale), Image.NEAREST)
    img.save(path)


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    out = args[0] if args else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "bin", "Cards")
    os.makedirs(out, exist_ok=True)
    sets = [(st, False) for st in SETS] + [(st, True) for st in FOUR_SETS]
    for (name, cw, ch, aspect, k, big), four in sets:
        if four:
            use_four_colours()
        s = make_set(cw, ch, k, big)
        palette, pixels = palette_of(s)
        write_ilbm(os.path.join(out, name + ".iff"), s.w, s.h, palette, pixels, aspect, transparent=0)
        if "--preview" in sys.argv:
            preview(os.path.join(out, name + ".png"), s, aspect)


if __name__ == "__main__":
    main()
