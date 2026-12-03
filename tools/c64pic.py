#!/usr/bin/env python3
"""Decode the C64 disk Hobbit room pictures from disk B (no emulator needed).

  c64pic.py DISK_A.D64 DISK_B.D64 OUTDIR [--no-fills]
        writes OUTDIR/roomNN.png (one per room, by the game's room numbers, as the
        Mac numbers its pictures; the end scene, room 254, is room00.png as on the Mac),
        title.png and index.txt (room, track,sector, rooms sharing it). With
        --no-fills, only the lines and points are drawn, and roomNN-lines.png has
        them as plain black-on-white line art too
DISK_A and DISK_B are your own images of the C64 disk version's two disks (.D64).
Worked out from the game's own code (the drive code it uploads, and the renderer
at 0x1700); the output matches what the game draws, byte for byte.

Disk B: pictures are chained sectors (bytes 0-1: next track/sector). In a picture's
first sector, byte 2 is the offset of a 0x63 marker and the picture follows it; in
the following sectors the data starts at byte 3, and a non-zero byte 2 is where the
picture ends in that sector. Disk A holds the room table (room, track, sector).

A picture stream (the C64 reads it through a 1K ring buffer at 0x0200):
  +0 colour data position: byte0 | (byte1 & 3) << 8, a ring offset (mod 1024)
  +2 header: word line-part end, bits used in its last byte, word fill-part end
     (both counted from +2), then four delta widths, as in the DOS section header
  +11 line bitstream, the DOS encoding (tools/hobbitpic.py): move bit, then a point
  fills: (y, x) byte pairs: a span flood fill of clear pixels from there (fill())
  colour data: bytes of colour << 4 | run length; a 0 run ends a pass. The first
     pass sets the foreground (bits set) colours of screen cells from the top left,
     the second the background colours.
The picture is a 256 x 152 one-bit image at x = 32 on the hires screen (40 x 19
cells of colour); outside it the cells start black on grey (0x0C).
"""
import os, sys

SPT = [21] * 17 + [19] * 7 + [18] * 6 + [17] * 10
PALETTE = [(0, 0, 0), (255, 255, 255), (175, 60, 88), (126, 243, 214), (170, 64, 245),
           (98, 213, 50), (44, 61, 236), (255, 255, 70), (183, 99, 30), (119, 83, 0),
           (238, 123, 149), (98, 98, 98), (148, 148, 148), (183, 255, 134), (115, 133, 255),
           (205, 205, 205)]                       # as VICE 3.10 shows them by default
W, H = 256, 152          # the picture
X0 = 32                  # its left edge on the 320-pixel screen
ROWS = 17                # cell rows written out (no picture uses more; the game's
                         # text window starts at screen line 134)


def sector(d, t, s):
    o = (sum(SPT[:t - 1]) + s) * 256
    return d[o:o + 256]


def stream(disk, t, s):
    """the bytes the drive sends after the 0x63 marker"""
    sec = sector(disk, t, s)
    y = sec[2]
    if sec[y] != 0x63:
        raise ValueError('no picture marker at T%d S%d' % (t, s))
    out = bytearray(sec[y + 1:])
    while True:
        t, s = sec[0], sec[1]
        sec = sector(disk, t, s)
        end = sec[2] or 256
        out += sec[3:end]
        if sec[2]:
            return bytes(out)


def room_table(disk_a):
    """{(track, sector): [rooms]} from the game's room table on disk A. Rooms 10 and
    49 are listed twice; the game uses the first entry (as DOS does), and the
    second entry for 49 sits where DOS has room 69, which has no picture here."""
    # the table is in the game core; find it by its start (barren rooms 52-61 share a picture)
    pics = {}
    for i in range(len(disk_a) - 30):
        b = disk_a[i:i + 30]
        if all(b[3 * k] == 0x34 + k and b[3 * k + 1:3 * k + 3] == b[1:3] for k in range(10)):
            break
    else:
        raise ValueError('room table not found on disk A')
    # read it as a stream of 254-byte sector payloads (the core is a file chain)
    o = i - i % 256
    data = disk_a[i:o + 256]
    nxt = disk_a[o:o + 2]
    while len(data) < 400 and nxt[0]:
        so = (sum(SPT[:nxt[0] - 1]) + nxt[1]) * 256
        data += disk_a[so + 2:so + 256]
        nxt = disk_a[so:so + 2]
    p = 0
    while data[p] != 0xFF:
        pics.setdefault((data[p + 1], data[p + 2]), []).append(data[p])
        p += 3
    return pics


class Reader:
    """reads the stream as the renderer does; .n counts bytes from +2"""
    def __init__(self, s):
        self.s = s; self.n = 0; self.bits = 8; self.cur = s[2]

    def byte(self):
        v = self.s[2 + self.n]; self.n += 1
        return v

    def bit(self):
        b = self.cur >> 7 & 1
        self.cur = self.cur << 1 & 0xFF
        self.bits -= 1
        if not self.bits:
            self.bits = 8; self.n += 1; self.cur = self.s[2 + self.n]
        return b

    def signed(self, n):
        v = -1 if self.bit() else 0
        for _ in range(n - 1):
            v = v << 1 | self.bit()
        return v


def render(s):
    """-> (bitmap rows of W ints 0/1, H rows; screen cells [ROWS][40] (fg, bg))"""
    bm = [[0] * W for _ in range(H)]

    def plot(x, y):
        if 0 <= x < W and 0 <= y < H:
            bm[y][x] = 1

    r = Reader(s)
    hdr = [r.byte() for _ in range(9)]
    line_end, last, fill_end = hdr[0] | hdr[1] << 8, hdr[2], hdr[3] | hdr[4] << 8
    w = hdr[5:9]
    r.cur = s[2 + r.n]

    def coord(width, old):
        if r.bit():
            n = width >> 4
            if n >= 8:
                return r.signed(n) & 0xFF
        else:
            n = width & 15
        return (old + r.signed(n)) & 0xFF

    x = y = 0
    while not (r.n == line_end and 8 - r.bits == last):
        move = r.bit()
        if r.bit():
            nx = coord(w[0], x); ny = coord(w[1], y)
        elif r.bit():
            nx, ny = x, coord(w[3], y)
        else:
            nx, ny = coord(w[2], x), y
        if move:
            plot(nx, ny)
        else:
            line(plot, x, y, nx, ny)
        x, y = nx, ny
    if last:
        r.n += 1
    while r.n != fill_end:
        fy = r.byte(); fx = r.byte()
        fill(bm, fx, fy)

    # colours: a ring position; find it at or after the end of the fills
    pos = s[0] | (s[1] & 3) << 8
    c = 2 + fill_end
    c += (pos - c) % 1024
    cells = [[0x0C] * 40 for _ in range(25)]
    flat = [0x0C] * 1000
    for shift in (4, 0):
        i = 0
        while True:
            b = s[c]; c += 1
            n = b & 15
            if not n:
                break
            for _ in range(n):
                if shift == 4:
                    flat[i] = b & 0xF0
                else:
                    flat[i] |= b >> 4
                i += 1
    cells = [[(flat[40 * row + col] >> 4, flat[40 * row + col] & 15) for col in range(40)]
             for row in range(25)]
    return bm, cells


def line(plot, x1, y1, x2, y2):
    """0x17AC: from (x1, y1), excluding it, to (x2, y2); error starts at major / 2"""
    dx, dy = abs(x2 - x1), abs(y2 - y1)
    sx = -1 if x2 < x1 else 1
    sy = -1 if y2 < y1 else 1
    major, minor = (dx, dy) if dx >= dy else (dy, dx)
    err = major >> 1
    x, y = x1, y1
    for _ in range(major):
        err += minor
        step = err >= major
        if step:
            err -= major
        if dx >= dy:
            x += sx
            if step: y += sy
        else:
            y += sy
            if step: x += sx
        plot(x, y)


def fill(bm, x, y):
    """0x1BAB: span flood fill. From a seed, go left over clear pixels, then set
    pixels rightwards until a set pixel or the edge, pushing a seed above and below
    at the start of each clear run there. A seed on a set pixel isn't skipped: the
    span starts at it, so a fill seeded on a line runs on to the right of it."""
    if not (0 <= x < W and 0 <= y < H):
        return
    stack = []
    while True:
        if not bm[y][x]:
            while x > 0 and not bm[y][x - 1]:
                x -= 1
        up = down = False
        while True:
            bm[y][x] = 1
            if y > 0 and not bm[y - 1][x]:
                if not up:
                    stack.append((x, y - 1)); up = True
            else:
                up = False
            if y < H - 1 and not bm[y + 1][x]:
                if not down:
                    stack.append((x, y + 1)); down = True
            else:
                down = False
            if x == W - 1 or bm[y][x + 1]:
                break
            x += 1
        if not stack:
            return
        x, y = stack.pop()


TITLE = (8, 0)           # disk A: the title screen, framed like a picture stream


def title(disk_a):
    """the title screen: a raw hires screen, 1K of cell colours (fg << 4 | bg)
    then the 8000-byte bitmap; the driver's start-up code shows it at 0xDC00/0xE000"""
    from PIL import Image
    s = stream(disk_a, *TITLE)
    scr, bitmap = s[:1000], s[0x400:0x400 + 8000]
    im = Image.new('RGB', (320, 200))
    px = im.load()
    for y in range(200):
        for x in range(320):
            c = scr[(y >> 3) * 40 + (x >> 3)]
            on = bitmap[(y >> 3) * 320 + (x & ~7) + (y & 7)] >> (7 - (x & 7)) & 1
            px[x, y] = PALETTE[c >> 4 if on else c & 15]
    return im


def image(bm, cells):
    """-> 320 x ROWS*8 RGB image as the screen shows it"""
    from PIL import Image
    im = Image.new('RGB', (320, ROWS * 8))
    px = im.load()
    for yy in range(ROWS * 8):
        for xx in range(320):
            fg, bg = cells[yy >> 3][xx >> 3]
            on = 0 <= xx - X0 < W and yy < H and bm[yy][xx - X0]
            px[xx, yy] = PALETTE[fg if on else bg]
    return im


def main():
    if len(sys.argv) < 4:
        raise SystemExit(__doc__)
    no_fills = '--no-fills' in sys.argv
    if no_fills:                    # lines and points only
        sys.argv.remove('--no-fills')
        global fill
        fill = lambda bm, x, y: None
    disk_a = open(sys.argv[1], 'rb').read()
    disk_b = open(sys.argv[2], 'rb').read()
    out = sys.argv[3]
    os.makedirs(out, exist_ok=True)
    pictures = room_table(disk_a)
    first = {}                      # the game takes a room's first entry
    for ts, rooms in pictures.items():
        for r in rooms:
            first.setdefault(r, ts)
    lines, done, art = [], {}, {}
    for (t, s), rooms in sorted(pictures.items()):
        try:
            bm, cells = render(stream(disk_b, t, s))
            done[t, s] = image(bm, cells)
            if no_fills:                # also plain line art, black on white
                from PIL import Image
                art[t, s] = Image.new('L', (W, ROWS * 8), 255)
                art[t, s].putdata([0 if y < H and bm[y][x] else 255
                                   for y in range(ROWS * 8) for x in range(W)])
        except (ValueError, IndexError) as e:
            print('T%d S%d (rooms %s) not decoded: %s' % (t, s, ' '.join(map(str, rooms)), e))
    for r, ts in sorted(first.items()):
        if ts in done:
            done[ts].save(os.path.join(out, 'room%02d.png' % (r if r != 254 else 0)))
            if ts in art:
                art[ts].save(os.path.join(out, 'room%02d-lines.png' % (r if r != 254 else 0)))
        same = [q for q in sorted(first) if first[q] == ts and q != r]
        lines.append('%3d  %2d,%-2d  %s' % (r if r != 254 else 0, ts[0], ts[1], ' '.join(map(str, same))))
    with open(os.path.join(out, 'index.txt'), 'w') as f:
        f.write('# room  track,sector  other rooms with the same picture   (room 0: the end scene, room 254 in the game)\n')
        f.writelines(l + '\n' for l in sorted(lines, key=lambda l: int(l.split()[0])))
    title(disk_a).save(os.path.join(out, 'title.png'))
    print('%d rooms (%d pictures) and title.png written to %s' % (len(first), len(done), out))

if __name__ == '__main__':
    main()
