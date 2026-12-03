#!/usr/bin/env python3
"""Decode the DOS (PC booter) Hobbit room pictures from your own copy of the disk.

  dospic.py HOBBIT.DAT OUTDIR    writes OUTDIR/roomNN.png (game room numbers, as the
                                 Mac numbers its pictures; the end scene, room 254,
                                 is room00.png), title.png and index.txt

HOBBIT.DAT is the game's 360K floppy as a raw image (40 cylinders, 2 heads, 9
sectors). The drawing is tools/hobbitpic.py, which matches the game's own drawing
pixel for pixel. Pictures are 320 x 152: the screen's picture area, without the text
window below it.

Where things are (the game's loader reads head 0 and steps the cylinder after
sector 9):
  the game     cylinder 24 sector 4, 0x73 sectors, loaded at 0x1800
  title        cylinder 8 sector 1, 0x20 sectors: CGA screen memory, palette 0
  room table   at [0x8703]: 3-byte entries room, word, FF ends it. The word is an
               offset into the picture table, or FFxx: the picture is in the game's
               own memory at the word stored at table + xx (Bag End, the end scene).
  pictures     table at 0xE55A, 3 bytes an entry: bits 3-7 of byte 0 = sectors,
               sector = (byte0 << 1 | byte1 >> 7) & 15, cylinder = (byte1 >> 1) & 63,
               start offset = (byte1 & 1) << 8 | byte2; all on head 1, reading on to
               the next cylinder of the same side. Entry 28 is a leftover no room uses.
"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from hobbitpic import render, palette, CGA

SPT = 9
STALE = {28}
MEMORY = {55: 0x0F, 56: 0x54}            # picture number here -> FFxx room-table value
PIC_ROWS = 152


def read_sectors(disk, c, s, n):
    """n sectors from cylinder c, sector s, head 0, as the loader reads them"""
    out = bytearray()
    for _ in range(n):
        off = (c * 2 * SPT + s - 1) * 512
        out += disk[off:off + 512]
        s += 1
        if s > SPT:
            s, c = 1, c + 1
    return bytes(out)


def pictures(disk):
    """-> {picture number: (packed data, [rooms])}"""
    m = read_sectors(disk, 24, 4, 0x73)
    b = lambda a: m[a - 0x1800]
    w = lambda a: b(a) | b(a + 1) << 8
    side1 = b''.join(disk[(c * 2 + 1) * SPT * 512:((c * 2 + 1) * SPT + SPT) * 512] for c in range(40))
    rooms = {}
    p = w(0x8703)
    while b(p) != 0xFF:
        rooms.setdefault(w(p + 1), []).append(b(p))
        p += 3
    out = {}
    for k in range(0xA8 // 3):
        b0, b1, b2 = (b(0xE55A + 3 * k + i) for i in range(3))
        if b0 == 0xFF:
            break
        n = b0 >> 3
        if not n or k in STALE:
            continue
        sec = ((b0 << 1) | (b1 >> 7)) & 15
        start = ((b1 >> 1 & 63) * SPT + sec - 1) * 512 + ((b1 & 1) << 8 | b2)
        out[k] = (side1[start:start + n * 512], sorted(rooms.get(3 * k, [])))
    for k, xx in MEMORY.items():
        a = w(0xE55A + xx)
        out[k] = (m[a - 0x1800:a - 0x1800 + 0x2000], rooms.get(0xFF00 | xx, []))
    return out


def title(disk):
    from PIL import Image
    v = read_sectors(disk, 8, 1, 0x20)
    pal = [CGA[0], CGA[2], CGA[4], CGA[6]]   # the loader's mode 4, palette 0
    im = Image.new('RGB', (320, 200))
    im.putdata([pal[v[(y & 1) * 0x2000 + (y >> 1) * 80 + x // 4] >> (6 - 2 * (x & 3)) & 3]
                for y in range(200) for x in range(320)])
    return im


def main():
    from PIL import Image
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    disk = open(sys.argv[1], 'rb').read()
    out = sys.argv[2]
    os.makedirs(out, exist_ok=True)
    lines = []
    for k, (data, rooms) in sorted(pictures(disk).items()):
        img, hdr = render(data)
        pal = palette(hdr)
        im = Image.new('RGB', (320, PIC_ROWS))
        im.putdata([pal[c] for row in img[:PIC_ROWS] for c in row])
        for r in rooms:
            n = r if r != 254 else 0
            im.save(os.path.join(out, 'room%02d.png' % n))
            lines.append((n, '%3d  %2d  %s' % (n, k, ' '.join(str(q) for q in rooms if q != r))))
    title(disk).save(os.path.join(out, 'title.png'))
    with open(os.path.join(out, 'index.txt'), 'w') as f:
        f.write('# room  picture-table entry  other rooms with the same picture   '
                '(room 0: the end scene, room 254 in the game)\n')
        f.writelines(l + '\n' for _, l in sorted(lines))
    print('%d rooms and title.png written to %s' % (len(lines), out))


if __name__ == '__main__':
    main()
