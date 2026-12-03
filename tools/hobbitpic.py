#!/usr/bin/env python3
"""Render the later-edition Hobbit pictures (DOS; the format the DOS code reads).
Exact: all 54 DOS pictures match the game's own drawing pixel for pixel.

Format, from the DOS drawing code (dos/bin/main.bin EFDE-F9xx):
  byte 0   header: bits 6-7 screen background, bits 4-5 picture background
           (CGA colours 0-3); bits 0-2 colour 0 and bit 3 the palette set (palette())
  then 3 sections, one per colour (the picture background + 1, + 2, + 3, mod 4):
    +0 height (lines)       +1 word: length of the line part (from the section start)
    +3 bits used in the line part's last byte      +4 word: section length
    +6..+9 delta widths, a nibble each (+6/+7: x/y when both change,
           +8: x alone, +9: y alone; high nibble if the "wide" bit is set,
           and a high nibble of 8 means an absolute 8-bit value)
    line part: a bitstream, MSB first, of elements:
        bit m; then the point: bit b; if b: x and y change; else bit c: c ? y : x
        m = 1: move to the point and plot it; m = 0: draw a line to it
    fill part: 3-byte records y, x, pattern (0-6): flood fill from (x, y)
The picture is 256 pixels wide, centred on the 320x200 CGA screen (x + 32) and
vertically in the top 152 lines (by the tallest section).
"""
import sys

# fill patterns: 8 rows x 2 bytes of 2-bit pixel masks (DOS table at F603)
PATTERNS = [
    [0xFF] * 16,
    [0x33, 0x33, 0xCC, 0xCC] * 4,
    [0xCC, 0xCC, 0x33, 0x33] * 4,
    [0xF0, 0xF0, 0x0F, 0x0F] * 4,
    [0x0F, 0x0F, 0xF0, 0xF0] * 4,
    [0x3C, 0x3C, 0xC3, 0xC3] * 4,
    [0xC3, 0xC3, 0x3C, 0x3C] * 4,
]


# the CGA's 16 colours (the game only uses the low-intensity eight)
CGA = [(0, 0, 0), (0, 0, 170), (0, 170, 0), (0, 170, 170), (170, 0, 0), (170, 0, 170),
       (170, 85, 0), (170, 170, 170), (85, 85, 85), (85, 85, 255), (85, 255, 85),
       (85, 255, 255), (255, 85, 85), (255, 85, 255), (255, 255, 85), (255, 255, 255)]


def palette(hdr):
    """EF27: INT 10h AH=0Bh: colour 0 = CGA colour hdr & 7, palette set (hdr >> 3) & 1,
    intensity off. Returns the RGB of CGA colours 0-3."""
    base = [2, 4, 6] if not hdr & 8 else [3, 5, 7]
    return [CGA[hdr & 7]] + [CGA[c] for c in base]


class Bits:
    def __init__(self, data, pos):
        self.d = data; self.p = pos; self.bit = 0      # bits used in d[p]

    def read(self, n=1):
        v = 0
        for _ in range(n):
            v = v << 1 | (self.d[self.p] >> (7 - self.bit)) & 1
            self.bit += 1
            if self.bit == 8: self.bit = 0; self.p += 1
        return v


def delta(bs, width, old):
    """F188: a coordinate: absolute 8-bit, or old + a signed delta"""
    if bs.read():
        width >>= 4
        if width == 8:
            return bs.read(8)
    width &= 15
    v = bs.read(width)
    if width and v & (1 << (width - 1)):
        v -= 1 << width
    return (old + v) & 0xFF


def render(pic, stages=None):
    """-> (200 rows of 320 CGA colour indices, header byte). If stages is a list,
    a copy of the screen is added to it after each section's lines and fills."""
    hdr = pic[0]
    screen_bg, pic_bg = hdr >> 6 & 3, hdr >> 4 & 3
    img = [[screen_bg if y < 152 else 0] * 320 for y in range(200)]
    secs = []
    p = 1
    for _ in range(3):
        secs.append(p)
        p += pic[p + 4] | pic[p + 5] << 8
    height = max(pic[s] for s in secs) + 1
    y0, x0 = (152 - height) >> 1, 32
    for y in range(height):
        for x in range(256):
            img[y0 + y][x0 + x] = pic_bg

    def plot(x, y, c):
        if 0 <= y0 + y < 200 and 0 <= x0 + x < 320:
            img[y0 + y][x0 + x] = c

    colour = pic_bg
    for s in secs:
        colour = (colour + 1) & 3
        snap = [row[:] for row in img]          # F09D: the screen before this section
        w = pic[s + 6:s + 10]
        end1 = s + (pic[s + 1] | pic[s + 2] << 8)
        lastbits = pic[s + 3]
        bs = Bits(pic, s + 10)
        x = y = 0
        while not (bs.p == end1 and bs.bit >= lastbits):
            if bs.p > end1:
                raise ValueError('bitstream overran the line part at section %d' % secs.index(s))
            move = bs.read()
            if bs.read():
                nx = delta(bs, w[0], x); ny = delta(bs, w[1], y)
            elif bs.read():
                nx, ny = x, delta(bs, w[3], y)
            else:
                nx, ny = delta(bs, w[2], x), y
            if move:
                plot(nx, ny, colour)
            else:
                line(plot, x, y, nx, ny, colour)
            x, y = nx, ny
        q = bs.p + (1 if bs.bit else 0)
        end = s + (pic[s + 4] | pic[s + 5] << 8)
        if stages is not None:
            stages.append([row[:] for row in img])
        while q < end:
            fill(img, y0, x0, pic[q + 1], pic[q], pic[q + 2], colour, pic[s], snap)
            q += 3
        if stages is not None:
            stages.append([row[:] for row in img])
    return img, hdr


def line(plot, x1, y1, x2, y2, c):
    """F257: Bresenham from (x1, y1), excluding it, to (x2, y2)"""
    dx, dy = abs(x2 - x1), abs(y2 - y1)
    sx = -1 if x2 < x1 else 1
    sy = -1 if y2 < y1 else 1
    if dy == 0:
        for i in range(1, dx + 1): plot(x1 + sx * i, y1, c)
        return
    if dx == 0:
        for i in range(1, dy + 1): plot(x1, y1 + sy * i, c)
        return
    major, minor = (dx, dy) if dx > dy else (dy, dx)
    err = major >> 1
    x, y = x1, y1
    for _ in range(major):
        err += minor
        step_minor = err > 0xFF or err >= major
        if step_minor:
            err -= major
        err &= 0xFF
        if dx > dy:
            x += sx
            if step_minor: y += sy
        else:
            y += sy
            if step_minor: x += sx
        plot(x, y, c)


def fill(img, y0, x0, x, y, pat, c, maxy, snap):
    """F673, ported statement by statement: a span fill that paints only pattern
    pixels, working on the screen itself (painted pixels become walls at once).
      - from a seed, go left over pixels not of colour c to the boundary (a c pixel,
        recorded if it's on a pattern hole) or x = 0;
      - then rightwards until the next c pixel: at each x look at the pixel below,
        then above (rows 0..maxy). A c pixel there is recorded if on a hole and
        clears that side's flag. Otherwise, if the flag is clear, push a seed there
        if the pixel is a pattern pixel, or if going left over hole pixels (not c)
        reaches a pattern pixel before a c pixel or x = 0; the flag is then set;
      - paint the pixel if the pattern has it; pop seeds (last in, first out) until
        one isn't colour c yet, and go on from it.
    Afterwards (F8A3) the recorded pixels, last first, are restored to the screen
    before this section (snap) if, going left, right, up or down over holes, one
    direction reaches a pattern pixel not of colour c before a c pixel or the edge."""
    p = PATTERNS[pat]
    def isc(x, y): return img[y0 + y][x0 + x] == c
    def pset(x, y): return p[(y & 7) * 2 + (x >> 2 & 1)] >> (6 - 2 * (x & 3)) & 3
    records, stack = [], [None]

    def side(x, yy, flag):
        """the pixel below or above: -> new flag"""
        if isc(x, yy):
            if not pset(x, yy):
                records.append((x, yy))
            return 0
        if flag:
            return flag
        if pset(x, yy):
            stack.append((x, yy)); return 1
        xx = x
        while xx > 0:
            xx -= 1
            if isc(xx, yy):
                return 0
            if pset(xx, yy):
                stack.append((x, yy)); return 1
        return 0

    while True:
        while True:                                   # F6C2: left to the boundary
            if isc(x, y):
                if not pset(x, y):
                    records.append((x, y))
                if x != 255:
                    x += 1
                break
            if x == 0:
                break
            x -= 1
        down = up = 0                                 # F70B
        while True:                                   # F711: the span
            if y != maxy:
                down = side(x, y + 1, down)
            if y != 0:
                up = side(x, y - 1, up)
            if pset(x, y):
                img[y0 + y][x0 + x] = c
            if x == 255:
                break
            x += 1
            if isc(x, y):
                if not pset(x, y):
                    records.append((x, y))
                break
        while True:                                   # F88F: next seed
            s = stack.pop()
            if s is None:
                break
            x, y = s
            if not isc(x, y):
                break
        if s is None:
            break

    def reaches(bx, by, dx, dy):
        x, y = bx, by
        while True:
            if (dx < 0 and x == 0) or (dx > 0 and x == 255) or (dy < 0 and y == 0) or (dy > 0 and y == maxy):
                return False
            x += dx; y += dy
            if isc(x, y):
                return False
            if pset(x, y):
                return True

    for bx, by in reversed(records):
        if any(reaches(bx, by, dx, dy) for dx, dy in ((-1, 0), (1, 0), (0, -1), (0, 1))):
            img[y0 + by][x0 + bx] = snap[y0 + by][x0 + bx]


if __name__ == '__main__':
    img, hdr = render(open(sys.argv[1], 'rb').read())
    print('header %02x' % hdr)
