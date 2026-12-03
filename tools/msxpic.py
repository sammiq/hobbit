#!/usr/bin/env python3
"""Decode the MSX Hobbit room pictures (22 rooms) from your own copy of the disk.

  msxpic.py DISK.dsk OUTDIR      writes OUTDIR/roomNN.png (game room numbers, as the
                                 Mac numbers its pictures), title.png and index.txt

DISK.dsk is the MSX disk (a 720K FAT12 image holding HOBBIT.BAS and the BLOADed
files HOBBIT, HOBBIT1-4). The pictures live in the game's memory, so the run-time
64K image is put together from those files as the loader does (memory_image()).
The output matches the game's drawing byte for byte. Worked out from the game's
code (drawer at 0xB710, called through the I/O table at 0x8625):

  Table at [0x8623] (0xD600): 3-byte entries (room, word), FF ends it; the picture is
    at table + word (mod 64K) (0xB22F).
  Picture: +0 word line-part end, +2 bits used in its last byte, +3 word fill-part
    end (both counted from +0), +5..+8 step widths: x and y when both change, x
    alone, y alone. Then from +9 a bitstream, MSB first: move bit; then bit b: if b,
    x then y change, else bit c: c ? y alone : x alone. Each coordinate: bit a: a ?
    an absolute 8-bit value : old + a signed value of the width's size. Move: plot
    the point; else a line to it (Bresenham, error from major / 2, the start point
    not plotted) (0xB869).
  Fills: (y, x) byte pairs, a span flood fill of clear pixels (0xB8CF): from the seed
    go left over clear pixels, then set pixels rightwards until a set pixel or the
    edge, pushing a seed above and below at the start of each clear run there.
  Colours (0xB982): bytes colour << 4 | (run - 1), over the 32 x 24 character cells
    (8 x 8 pixels) of SCREEN 2, row by row. A first pass over all 768 cells sets the
    background colours, a second sets the foreground colours. The screen starts with
    pattern 0 and colour 0xFE.
The picture uses SCREEN 2's 256 x 192 bitmap; the game shows the top 128 lines (the
name table's bottom third shows the text window instead, 0xBA18).
"""
import os, sys

# TMS9918 colours as openMSX shows them
PALETTE = [(0, 0, 0), (0, 0, 0), (33, 200, 66), (94, 220, 120), (84, 85, 237),
           (125, 118, 252), (212, 82, 77), (66, 235, 245), (252, 85, 84), (255, 121, 120),
           (212, 193, 84), (230, 206, 128), (33, 176, 59), (201, 91, 186), (204, 204, 204),
           (255, 255, 255)]
W, H, SHOWN = 256, 192, 128


def pictures(ram):
    """{room: address}"""
    w = lambda a: ram[a] | ram[a + 1] << 8
    t = w(0x8623)
    out = {}
    while ram[t] != 0xFF:
        out[ram[t]] = (w(t + 1) + w(0x8623)) & 0xFFFF
        t += 3
    return out


class Bits:
    def __init__(self, d, p):
        self.d = d; self.p = p; self.n = 0          # bits used in d[p]

    def bit(self):
        b = self.d[self.p] >> (7 - self.n) & 1
        self.n += 1
        if self.n == 8:
            self.n = 0; self.p += 1
        return b

    def signed(self, n):
        v = -1 if self.bit() else 0
        for _ in range(n - 1):
            v = v << 1 | self.bit()
        return v


def render(ram, a):
    """-> (bitmap [H][W] of 0/1, cells: 768 bytes fg << 4 | bg, row by row)"""
    d = ram
    line_end = d[a] | d[a + 1] << 8
    last = d[a + 2]
    fill_end = d[a + 3] | d[a + 4] << 8
    wx, wy, wxa, wya = d[a + 5:a + 9]
    bm = [[0] * W for _ in range(H + 64)]          # y up to 255 (no clipping)

    def plot(x, y):
        bm[y][x] = 1

    r = Bits(d, a + 9)

    def coord(width, old):
        if r.bit():
            return r.signed(8) & 0xFF
        return (old + r.signed(width)) & 0xFF

    x = y = 0
    while not (r.p - a == line_end and r.n == last):
        move = r.bit()
        if r.bit():
            nx = coord(wx, x); ny = coord(wy, y)
        elif r.bit():
            nx, ny = x, coord(wya, y)
        else:
            nx, ny = coord(wxa, x), y
        if move:
            plot(nx, ny)
        else:
            line(plot, x, y, nx, ny)
        x, y = nx, ny
    p = r.p + (1 if r.n else 0)
    while p - a != fill_end:
        fy, fx = d[p], d[p + 1]
        p += 2
        fill(bm, fx, fy)
    cells = [0xFE] * 768                           # fg << 4 | bg, one byte a cell
    for k in (0, 1):
        i = 0
        while i < 768:
            b = d[p]; p += 1
            for _ in range((b & 15) + 1):
                if k == 0:
                    cells[i] = b >> 4                # first pass: background
                else:
                    cells[i] |= b & 0xF0             # second: foreground
                i += 1
    return bm[:H], cells


def line(plot, x1, y1, x2, y2):
    dx, dy = abs(x2 - x1), abs(y2 - y1)
    sx = -1 if x2 < x1 else 1
    sy = -1 if y2 < y1 else 1
    if dx >= dy:
        major, minor = dx, dy
    else:
        major, minor = dy, dx
    err = major >> 1
    x, y = x1, y1
    for _ in range(major):
        err += minor
        step = err > 0xFF or err >= major
        if step:
            err -= major
        err &= 0xFF
        if dx >= dy:
            x += sx
            if step: y += sy
        else:
            y += sy
            if step: x += sx
        plot(x & 0xFF, y & 0xFF)


def fill(bm, x, y):
    stack = [(x, y)]
    while stack:
        x, y = stack.pop()
        while x > 0 and not bm[y][x - 1]:
            x -= 1
        up = down = False
        while True:
            bm[y][x] = 1
            if y > 0:
                if bm[y - 1][x]:
                    up = False
                elif not up:
                    stack.append((x, y - 1)); up = True
            if y < 255:
                if bm[y + 1][x]:
                    down = False
                elif not down:
                    stack.append((x, y + 1)); down = True
            if x == 255 or bm[y][x + 1]:
                break
            x += 1


def image(bm, cells, rows=SHOWN):
    from PIL import Image
    im = Image.new('RGB', (W, rows))
    px = im.load()
    for y in range(rows):
        for x in range(W):
            c = cells[(y >> 3) * 32 + (x >> 3)]
            px[x, y] = PALETTE[c >> 4 if bm[y][x] else c & 15]
    return im


def screen2(v):
    """a whole SCREEN 2 picture from VRAM: patterns 0x0000, names 0x1800, colours 0x2000"""
    from PIL import Image
    im = Image.new('RGB', (256, 192))
    px = im.load()
    for y in range(192):
        for x in range(256):
            name = v[0x1800 + (y >> 3) * 32 + (x >> 3)]
            a = (y >> 6) * 0x800 + name * 8 + (y & 7)
            c = v[0x2000 + a]
            px[x, y] = PALETTE[c >> 4 if v[a] >> (7 - (x & 7)) & 1 else c & 15]
    return im


def fat12_files(disk):
    """{name: bytes} of the files in the root directory of a FAT12 disk image"""
    import struct
    bps, spc, reserved, nfats, nroot = struct.unpack_from('<HBHBH', disk, 11)
    spf = struct.unpack_from('<H', disk, 22)[0]
    fat = disk[reserved * bps:(reserved + spf) * bps]
    root = (reserved + nfats * spf) * bps
    data = root + nroot * 32
    def next_cluster(c):
        v = fat[c * 3 // 2] | fat[c * 3 // 2 + 1] << 8
        return v >> 4 if c & 1 else v & 0xFFF
    files = {}
    for i in range(nroot):
        e = disk[root + 32 * i:root + 32 * i + 32]
        if e[0] in (0, 0xE5) or e[11] & 0x18:
            continue
        name = e[:8].decode('latin1').strip() + ('.' + e[8:11].decode('latin1').strip() if e[8:11].strip() else '')
        size = struct.unpack_from('<I', e, 28)[0]
        c, out = struct.unpack_from('<H', e, 26)[0], bytearray()
        while 2 <= c < 0xFF8 and len(out) < size:
            a = data + (c - 2) * spc * bps
            out += disk[a:a + spc * bps]
            c = next_cluster(c)
        files[name.upper()] = bytes(out[:size])
    return files


def memory_image(disk):
    """-> (64K run-time memory, title screen VRAM): HOBBIT.BAS BLOADs each file
    and runs it: HOBBIT1 and HOBBIT2 are copied to 0x0000 and 0x4000, HOBBIT4
    stays at 0x8000, HOBBIT3 is parked in video memory and copied to 0xD200, and
    HOBBIT is the title screen's video memory"""
    import struct
    files = fat12_files(disk)
    def bload(name):
        d = files[name]
        sa, ea, _ = struct.unpack_from('<HHH', d, 1)
        return sa, d[7:7 + ea - sa + 1]
    ram = bytearray(0x10000)
    ram[0x0000:0x4000] = bload('HOBBIT1')[1][:0x4000]
    ram[0x4000:0x8000] = bload('HOBBIT2')[1][:0x4000]
    ram[0x8000:0xD200] = bload('HOBBIT4')[1][:0xD200 - 0x8000]
    sa, h3 = bload('HOBBIT3')
    ram[0xD200:0xF000] = h3[0xA200 - sa:0xA200 - sa + 0x1E00]
    return bytes(ram), bload('HOBBIT')[1][:0x3800]


def main():
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    ram, title_vram = memory_image(open(sys.argv[1], 'rb').read())
    out = sys.argv[2]
    os.makedirs(out, exist_ok=True)
    pics = pictures(ram)
    for room, a in sorted(pics.items()):
        image(*render(ram, a)).save(os.path.join(out, 'room%02d.png' % room))
    screen2(title_vram).save(os.path.join(out, 'title.png'))
    with open(os.path.join(out, 'index.txt'), 'w') as f:
        f.write('# room  address in the run-time memory image\n')
        f.writelines('%3d  %04X\n' % (r, a) for r, a in sorted(pics.items()))
    print('%d rooms and title.png written to %s' % (len(pics), out))


if __name__ == '__main__':
    main()
