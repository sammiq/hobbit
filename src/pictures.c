/* Mac Hobbit 1.1 port: room pictures (FUN_00018dba, FUN_00018e04, FUN_00018f52,
 * FUN_0001903e, FUN_00019142, FUN_000193a4), handed to the front end
 * (platform_picture), and saved as PNG files on request (picture_save).
 *
 * The picture section starts at the long at data fork +8: a long n, then an
 * n-byte index of 6-byte entries (picture = room number, 24-bit offset from the
 * section start, 16-bit length; FF ends it). A picture is a 240x128 Spectrum-style
 * screen: 30x16 cells of 8x8, each an attribute byte (paper (a>>3)&15, ink
 * (a>>3&8)+(a&7); bit 7 = compressed) and 8, 1 or 0 bitmap bytes, then triples
 * (colour, x, y) setting single pixels. The Mac draws it doubled to 480x256 with
 * a dither pattern per colour (tables in the A5 globals from CODE 256).
 *
 * picture_save writes it twice: roomNN.png in the Spectrum colours and
 * roomNN-mac.png as the Mac showed it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mem.h"
#include "hobbit.h"
#include "platform.h"

static const char *datapath;
static uint8_t *index_;                   /* DAT_00015264 */
static uint32_t base, nindex;
static int pending = -1;                  /* picture to draw at picture_close */
static int last = -1;
                                          /* DAT_000154a0: picture last drawn */

static uint8_t pic[0x1900];               /* DAT_00015268 */
static uint8_t bitmap[0x3C00];            /* DAT_00015260: 480x256, 60 bytes a row */
static uint8_t colour[128][240];

#define PAT(t, c) rb(0x154aa + 0x10 * (t) + (c))   /* dither: 0 even row, 1 even row lower line,
                                                       2 odd row, 3 odd row lower line */
#define EXPAND(n) rb(0x154ea + (n))       /* nibble -> doubled bits */
#define EMASK(n)  rb(0x154fa + (n))
#define PMASK(n)  rb(0x1550a + (n))
#define PKEEP(n)  rb(0x1550e + (n))

void pictures_init(const char *data)
{
    datapath = data;
    FILE *f = fopen(data, "rb");
    uint8_t b[4];
    if (!f) return;
    if (fseek(f, 8, SEEK_SET) == 0 && fread(b, 1, 4, f) == 4) {
        base = (uint32_t)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3];
        if (fseek(f, base, SEEK_SET) == 0 && fread(b, 1, 4, f) == 4) {
            nindex = (uint32_t)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3];
            index_ = malloc(nindex);
            if (index_ && fread(index_, 1, nindex, f) != nindex) { free(index_); index_ = 0; }
        }
    }
    fclose(f);
}

static int find(int n)                    /* FUN_00018dba */
{
    for (uint32_t i = 0; index_ && i + 6 <= nindex && index_[i] != 0xFF; i += 6)
        if (index_[i] == n) return (int)i;
    return -1;
}

static void cell_fill(int cx, int cy, int c)          /* FUN_0001903e */
{
    int o = cx * 2 + cy * 0x3C0;
    for (int r = 0; r < 8; r++, o += 0x78) {
        int t = (r & 1) * 2;
        bitmap[o] = bitmap[o + 1] = PAT(t, c);
        bitmap[o + 0x3C] = bitmap[o + 0x3D] = PAT(t + 1, c);
    }
}

static void cell_row(int cx, int cy, int r, int bits, int c)   /* FUN_00019142 */
{
    int o = cx * 2 + r * 0x78 + cy * 0x3C0, t = (r & 1) * 2;
    uint8_t m1 = EXPAND(bits >> 4 & 15), m2 = EXPAND(bits & 15);
    uint8_t k1 = EMASK(bits >> 4 & 15), k2 = EMASK(bits & 15);
    bitmap[o] = (PAT(t, c) & m1) | (k1 & bitmap[o]);
    bitmap[o + 0x3C] = (PAT(t + 1, c) & m1) | (k1 & bitmap[o + 0x3C]);
    bitmap[o + 1] = (PAT(t, c) & m2) | (k2 & bitmap[o + 1]);
    bitmap[o + 0x3D] = (PAT(t + 1, c) & m2) | (k2 & bitmap[o + 0x3D]);
}

static void plot(int x, int y, int c)     /* FUN_000193a4 */
{
    int o = x / 4 + y * 0x78, t = (y & 1) * 2;
    if (o + 0x3C >= (int)sizeof bitmap) return;
    bitmap[o] = (PAT(t, c) & PMASK(x & 3)) | (PKEEP(x & 3) & bitmap[o]);
    bitmap[o + 0x3C] = (PAT(t + 1, c) & PMASK(x & 3)) | (PKEEP(x & 3) & bitmap[o + 0x3C]);
}

static int draw(int i)                    /* FUN_00018e04 + FUN_00018f52 */
{
    uint32_t off = (uint32_t)index_[i + 1] << 16 | index_[i + 2] << 8 | index_[i + 3];
    int len = index_[i + 4] << 8 | index_[i + 5];
    FILE *f = fopen(datapath, "rb");
    if (!f) return 0;
    if (len > (int)sizeof pic || fseek(f, base + off, SEEK_SET) || fread(pic, 1, len, f) != (size_t)len) {
        fclose(f);
        return 0;
    }
    fclose(f);
    int p = 0;
    for (int cy = 0; cy < 16; cy++)
        for (int cx = 0; cx < 30; cx++) {
            uint8_t a = pic[p++];
            int paper = a >> 3 & 15, ink = (a >> 3 & 8) + (a & 7);
            uint8_t rows[8];
            if (!(a & 0x80)) { memcpy(rows, pic + p, 8); p += 8; }
            else if (paper == ink) memset(rows, 0, 8);
            else memset(rows, pic[p++], 8);
            cell_fill(cx, cy, paper);
            if (!(a & 0x80) || paper != ink)
                for (int r = 0; r < 8; r++) cell_row(cx, cy, r, rows[r], ink);
            for (int r = 0; r < 8; r++)
                for (int b = 0; b < 8; b++)
                    colour[cy * 8 + r][cx * 8 + b] = rows[r] & (0x80 >> b) ? ink : paper;
        }
    for (; p + 3 <= len; p += 3) {
        int c = pic[p] & 15, x = pic[p + 1], y = pic[p + 2];
        plot(x, y, c);
        if (x < 240 && y < 128) colour[y][x] = c;
    }
    return 1;
}

/* ---- a small PNG writer (stored deflate blocks, no zlib needed) ---- */

static uint32_t crc_table[256];

static uint32_t crc(uint32_t c, const uint8_t *p, size_t n)
{
    if (!crc_table[1])
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t v = i;
            for (int k = 0; k < 8; k++) v = v & 1 ? 0xEDB88320u ^ (v >> 1) : v >> 1;
            crc_table[i] = v;
        }
    c = ~c;
    while (n--) c = crc_table[(c ^ *p++) & 0xFF] ^ (c >> 8);
    return ~c;
}

static void put32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }

static void chunk(FILE *f, const char *type, const uint8_t *data, uint32_t n)
{
    uint8_t h[8];
    put32(h, n);
    memcpy(h + 4, type, 4);
    fwrite(h, 1, 8, f);
    fwrite(data, 1, n, f);
    uint32_t c = crc(crc(0, (const uint8_t *)type, 4), data, n);
    put32(h, c);
    fwrite(h, 1, 4, f);
}

/* raw: h rows of (filter byte 0 + rowbytes) */
static void write_png(const char *path, int w, int h, int bits, int ctype,
                      const uint8_t *plte, int nplte, const uint8_t *raw, uint32_t n)
{
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    uint8_t ih[13];
    put32(ih, w); put32(ih + 4, h);
    ih[8] = bits; ih[9] = ctype; ih[10] = ih[11] = ih[12] = 0;
    chunk(f, "IHDR", ih, 13);
    if (plte) chunk(f, "PLTE", plte, nplte * 3);
    uint32_t nblk = (n + 65534) / 65535, zn = 2 + n + 5 * nblk + 4;
    uint8_t *z = malloc(zn), *q = z;
    uint32_t a = 1, b = 0;
    *q++ = 0x78; *q++ = 0x01;
    for (uint32_t i = 0; i < n; ) {
        uint32_t k = n - i > 65535 ? 65535 : n - i;
        *q++ = i + k == n;
        *q++ = k; *q++ = k >> 8; *q++ = ~k; *q++ = ~k >> 8;
        memcpy(q, raw + i, k);
        q += k;
        i += k;
    }
    for (uint32_t i = 0; i < n; i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
    put32(q, b << 16 | a);
    chunk(f, "IDAT", z, zn);
    chunk(f, "IEND", (const uint8_t *)"", 0);
    free(z);
    fclose(f);
}

const uint8_t spectrum_rgb[16][3] = {
    {0, 0, 0}, {0, 0, 0xCD}, {0xCD, 0, 0}, {0xCD, 0, 0xCD}, {0, 0xCD, 0}, {0, 0xCD, 0xCD}, {0xCD, 0xCD, 0}, {0xCD, 0xCD, 0xCD},
    {0, 0, 0}, {0, 0, 0xFF}, {0xFF, 0, 0}, {0xFF, 0, 0xFF}, {0, 0xFF, 0}, {0, 0xFF, 0xFF}, {0xFF, 0xFF, 0}, {0xFF, 0xFF, 0xFF} };

/* write the picture last drawn (room n) to dir as roomNN.png and roomNN-mac.png */
void picture_save(const char *dir, int n)
{
    static uint8_t raw[256 * 241];
    char path[1024];
    uint8_t *q = raw;
    for (int y = 0; y < 128; y++) {               /* colour: 4-bit palette */
        *q++ = 0;
        for (int x = 0; x < 240; x += 2) *q++ = colour[y][x] << 4 | colour[y][x + 1];
    }
    snprintf(path, sizeof path, "%s/room%02d.png", dir, n);
    write_png(path, 240, 128, 4, 3, &spectrum_rgb[0][0], 16, raw, q - raw);
    q = raw;
    for (int y = 0; y < 256; y++) {               /* the Mac's bitmap: 1 = black */
        *q++ = 0;
        for (int x = 0; x < 60; x++) *q++ = ~bitmap[y * 60 + x];
    }
    snprintf(path, sizeof path, "%s/room%02d-mac.png", dir, n);
    write_png(path, 480, 256, 1, 0, NULL, 0, raw, q - raw);
}

/* picture_show: a room's picture is to be shown (flag 0: only note if it's the current one) */
void picture_show(int16_t n, int16_t flag)  /* jt_33 */
{
    if (!index_) return;
    if (flag && find(n) >= 0) pending = n;
}

/* picture_close: the picture window opens: draw it (only if it changed, as the Mac does) */
void picture_close(void)  /* jt_34 */
{
    if (pending < 0) return;
    int n = pending, i = find(n);
    pending = -1;
    if (i < 0 || n == last) return;
    last = n;
    if (draw(i)) platform_picture(n, &colour[0][0], bitmap);
}
