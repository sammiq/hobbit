#!/usr/bin/env python3
"""Render a BBC MODE 7 (teletext, SAA5050) screen: 40 x 25 bytes -> a PNG.

  teletext.py SCREEN.bin OUT.png

Each cell is 12 x 20 pixels (480 x 500). Mosaic graphics are drawn exactly; text
uses a system monospace font as a stand-in for the SAA5050's character set.
Handles the alphanumeric and graphics colours (set-after), new/black background,
contiguous/separated graphics, hold/release graphics and double height.
"""
import sys

CW, CH = 12, 20
COLOURS = [(0, 0, 0), (255, 0, 0), (0, 255, 0), (255, 255, 0),
           (0, 0, 255), (255, 0, 255), (0, 255, 255), (255, 255, 255)]
FONT = '/usr/share/fonts/liberation-mono-fonts/LiberationMono-Bold.ttf'


def render(screen):
    from PIL import Image, ImageDraw, ImageFont
    im = Image.new('RGB', (40 * CW, 25 * CH))
    dr = ImageDraw.Draw(im)
    try:
        font = ImageFont.truetype(FONT, 17)
    except OSError:
        font = ImageFont.load_default()
    glyphs = {}

    def glyph(ch, fg, bg):
        """a CW x CH cell image of a character"""
        key = (ch, fg, bg)
        if key not in glyphs:
            g = Image.new('RGB', (CW, CH), bg)
            ImageDraw.Draw(g).text((CW // 2, CH // 2), ch, fill=fg, font=font, anchor='mm')
            glyphs[key] = g
        return glyphs[key]

    def mosaic(code, fg, bg, separated):
        g = Image.new('RGB', (CW, CH), bg)
        d = ImageDraw.Draw(g)
        rows = [(0, 6), (6, 14), (14, 20)]
        for i, (y0, y1) in enumerate(rows):
            for j, (x0, x1) in enumerate(((0, 6), (6, 12))):
                bit = (1, 2, 4, 8, 16, 64)[i * 2 + j]
                if code & bit:
                    if separated:                 # a gap of 2 pixels at the left and bottom
                        d.rectangle((x0 + 2, y0, x1 - 1, y1 - 3), fill=fg)
                    else:
                        d.rectangle((x0, y0, x1 - 1, y1 - 1), fill=fg)
        return g

    below = None                                  # the row a double-height row covers
    for row in range(25):
        line = [c & 0x7F for c in screen[row * 40:row * 40 + 40]]
        cells = []
        fg, bg, graphics, separated, hold, held, double = 7, 0, False, False, False, 0x20, False
        for col, c in enumerate(line):
            # set-at codes
            if c == 0x1C: bg = 0
            elif c == 0x1D: bg = fg
            elif c == 0x19: separated = False
            elif c == 0x1A: separated = True
            elif c == 0x1E: hold = True
            elif c == 0x0C: double = False
            if c < 0x20:
                shown = ('mosaic', held, separated) if graphics and hold else None
            elif graphics and (c < 0x40 or c >= 0x60):
                shown = ('mosaic', c, separated); held = c
            else:
                shown = ('char', c)
            cells.append((shown, COLOURS[fg], COLOURS[bg], double))
            # set-after codes
            if 0x01 <= c <= 0x07: fg, graphics = c, False; held = 0x20
            elif 0x11 <= c <= 0x17: fg, graphics = c - 0x10, True
            elif c == 0x0D: double = True
            elif c == 0x1F: hold = False
        for col, (shown, f, b, dbl) in enumerate(cells):
            if below is not None and row == below[0]:
                continue                          # drawn by the row above
            if shown is None:
                g = Image.new('RGB', (CW, CH), b)
            elif shown[0] == 'mosaic':
                g = mosaic(shown[1], f, b, shown[2])
            else:
                g = glyph({0x23: '£', 0x5F: '#', 0x60: '—'}.get(shown[1], chr(shown[1])), f, b)   # SAA5050 differences from ASCII
            if dbl:
                g = g.resize((CW, CH * 2))
            im.paste(g, (col * CW, row * CH))
        if any(d for *_, d in cells) and (below is None or below[0] != row):
            below = (row + 1,)
        elif below is not None and below[0] == row:
            below = None
    return im


if __name__ == '__main__':
    render(open(sys.argv[1], 'rb').read()).save(sys.argv[2])
