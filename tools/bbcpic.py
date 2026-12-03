#!/usr/bin/env python3
"""Decode the BBC Micro Hobbit room pictures from the picture disk (disk 2 of 3).

  bbcpic.py PICTURE_DISK.ssd OUTDIR [C64_DISK_B.D64]
        writes OUTDIR/roomNN.png (one per room, by the game's room numbers, as the
        Mac numbers its pictures) and index.txt. Room 0 is the end scene (the C64's and DOS's room
        254). Some copies of the picture disk have lost part of it (the TOSEC
        "[h TSTH]" image: track 28 sectors 3-9 never written, all E5); since the
        BBC pictures are the C64's, a C64 disk B, if given, supplies a picture that
        won't decode.
  bbcpic.py --title GAME_DISK.ssd OUT.png
        the title ("cover page"): a MODE 7 teletext screen, 1K from track 15 sector
        0 of the game disk (the boot loader reads it to 0x7C00), drawn by
        tools/teletext.py (the text in a stand-in font)

The BBC pictures are the C64 disk version's picture data (tools/c64pic.py): the same
streams byte for byte, lines, fills and colour data in C64 colour numbers. What the
BBC adds, from its renderer (loaded at 0x4E00 from the picture disk's sector 10):

  Disk: a plain 80-track DFS image with no catalogue. Sector 8 is the index: byte r
    (room r) is an offset within sector 8 of a (track, sector, sectors) entry; a
    picture starts at the beginning of that sector (sector number = track * 10 + sector).
  Stream: bytes 0-1 are the colour data's offset (a plain offset, not the C64's
    ring position); then as on the C64.
  Screen: a 4-colour mode, 256 x 128 (CRTC: 64 columns, 16 character rows), so only
    the top 128 lines of the 256 x 152 picture show. The picture is drawn one bit a
    pixel (the C64 code, ported), then converted cell by cell (0x5543): each C64
    colour becomes a pair of BBC colours by the table at 0x5618, and a pixel takes the
    pair's second colour where x and y are both odd, else the first (a 2x2 dither);
    set pixels use the cell's foreground colour, clear ones its background.
  Palette (0x5693): colour 0 black, 1 red, 2 green, 3 blue.
"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import c64pic

# 0x5618: C64 colour -> two BBC colours (high 2 bits, low 2 bits)
C64_TO_BBC = [0x00, 0x0A, 0x05, 0x0E, 0x0D, 0x08, 0x0C, 0x09,
              0x06, 0x04, 0x05, 0x03, 0x03, 0x0B, 0x0F, 0x00]
PALETTE = [(0, 0, 0), (255, 0, 0), (0, 255, 0), (0, 0, 255)]
W, H = 256, 128
INDEX = 8                # the sector holding the room index


def index(disk):
    """{room: (track, sector, sectors)}"""
    s = disk[INDEX * 256:INDEX * 256 + 256]
    first = min(s[r] for r in range(0x59))         # the entries follow the room bytes
    rooms = {}
    for r in range(first):
        v = s[r]
        if first <= v <= 253:
            rooms[r] = tuple(s[v:v + 3])
    return rooms


def stream(disk, t, s, n):
    k = t * 10 + s
    return disk[k * 256:(k + n) * 256]


def render(s):
    """-> W x H rows of BBC colours 0-3"""
    # the bitmap and the cells are the C64's; the colour pointer is a plain offset
    bm, cells = c64pic.render(fix_colour_pointer(s))
    img = [[0] * W for _ in range(H)]
    for y in range(H):
        for x in range(W):
            fg, bg = cells[y >> 3][(x >> 3) + 4]
            v = C64_TO_BBC[fg if bm[y][x] else bg]
            pair = (v >> 2, v & 3)
            img[y][x] = pair[1] if (x & 1) and (y & 1) else pair[0]
    return img


def fix_colour_pointer(s):
    """c64pic.render finds the colours from a ring position at or after the fills;
    give it the BBC's plain offset in that form"""
    off = s[0] | s[1] << 8
    return bytes([off & 0xFF, (s[1] & 0xFC) | (off >> 8 & 3)]) + s[2:]


def image(img):
    from PIL import Image
    im = Image.new('RGB', (W, H))
    im.putdata([PALETTE[c] for row in img for c in row])
    return im


def from_c64(disk_b, s):
    """the C64 stream with the same header as BBC stream s, with the BBC's pointer"""
    for t in range(1, 36):
        for sec in range(c64pic.SPT[t - 1]):
            try:
                c = c64pic.stream(disk_b, t, sec)
            except (ValueError, IndexError):
                continue
            if c[2:11] == s[2:11]:
                return s[:2] + c[2:]
    raise ValueError('no C64 picture has this header')


TITLE = 15 * 10 + 0      # game disk: the teletext cover page


def title(game_disk):
    import teletext
    return teletext.render(game_disk[TITLE * 256:TITLE * 256 + 1000])


def main():
    if sys.argv[1] == '--title':
        title(open(sys.argv[2], 'rb').read()).save(sys.argv[3])
        return
    disk = open(sys.argv[1], 'rb').read()
    out = sys.argv[2]
    disk_b = open(sys.argv[3], 'rb').read() if len(sys.argv) > 3 else None
    os.makedirs(out, exist_ok=True)
    rooms = index(disk)
    done, lines = {}, []
    for r, (t, s, n) in sorted(rooms.items()):
        if (t, s) not in done:
            data = stream(disk, t, s, n)
            try:
                done[t, s] = image(render(data))
            except (ValueError, IndexError) as e:
                done[t, s] = None
                if disk_b:
                    try:
                        done[t, s] = image(render(from_c64(disk_b, data)))
                        print('room %d (T%d S%d): damaged here, taken from the C64 disk' % (r, t, s))
                    except (ValueError, IndexError):
                        pass
                if not done[t, s]:
                    print('room %d (T%d S%d) not decoded: %s' % (r, t, s, e))
        if done[t, s]:
            done[t, s].save(os.path.join(out, 'room%02d.png' % r))
        same = [q for q in sorted(rooms) if rooms[q][:2] == (t, s) and q != r]
        lines.append('%3d  %2d,%d  %2d  %s' % (r, t, s, n, ' '.join(map(str, same))))
    with open(os.path.join(out, 'index.txt'), 'w') as f:
        f.write('# room  track,sector  sectors  other rooms with the same picture\n')
        f.writelines(l + '\n' for l in lines)
    print('%d rooms (%d pictures) indexed; images written to %s' % (len(rooms), len(done), out))


if __name__ == '__main__':
    main()
