/* Mac Hobbit 1.1 port: room pictures, handed to the front end
 * (platform_picture), and saved as PNG files on request (picture_save).
 *
 * The picture section starts at the long at data fork +8: a long n, then an
 * n-byte index (FF ends it) of entries: picture = room number, 24-bit offset
 * from the section start, and in The Hobbit a 16-bit length.
 *
 * The Hobbit (FUN_00018dba, FUN_00018e04, FUN_00018f52, FUN_0001903e,
 * FUN_00019142, FUN_000193a4): a 240x128 Spectrum-style screen (176x136 in The
 * Shadows of Mordor: profile->cells_w and cells_h), 30x16 cells of
 * 8x8, each an attribute byte (paper (a>>3)&15, ink (a>>3&8)+(a&7); bit 7 =
 * compressed) and 8, 1 or 0 bitmap bytes, then triples (colour, x, y) setting
 * single pixels. The Mac draws it doubled to 480x256.
 *
 * The Fellowship of the Ring (its FUN_0001910e, FUN_0001925a, FUN_00019404,
 * FUN_000194a2, FUN_0001956a): a C64 multicolour character screen, 24x20 cells
 * of 4x8 double-width pixels (192x160). A tile count n (0 = 256), the three
 * shared colours (for pixel values 0-2), n tiles of 8 bytes (2 bits a pixel),
 * the 480 cells' tile numbers, then their colours (for value 3), a nibble each,
 * high nibble first. The last row of cells leaves value 0 unpainted. The Mac
 * draws each pixel as 4x2 (384x320).
 *
 * Both Macs draw a colour as a dither pattern that depends on the row's parity
 * (tables in the A5 globals from CODE 256).
 *
 * The Crack of Doom (FUN_00018efe): the Mac's own 1-bit bitmap, 352x304 (44
 * bytes a row), PackBits-compressed: a byte n < 0x80 is followed by n + 1
 * bytes to copy, otherwise the next byte is repeated 0x101 - n times. There
 * is no colour version (struct picture's pixels are NULL).
 *
 * picture_save writes it twice: roomNN.png in the original colours and
 * roomNN-mac.png as the Mac showed it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mem.h"
#include "hobbit.h"
#include "platform.h"

static const char *datapath;
static uint8_t *index_;
static uint32_t base, nindex;
static int pending = -1;                  /* picture to draw at picture_close */
static int last = -1;                     /* picture last drawn */

static uint8_t pic[0x4000];               /* the picture's bytes */
static uint8_t bitmap[0x3C00];            /* the Mac's: 480x256, 384x320 or 352x304 */
static uint8_t colour[160 * 240];         /* in its own colours */
static struct picture shown;

static const uint8_t spectrum_rgb[16][3] = {
    {0, 0, 0}, {0, 0, 0xCD}, {0xCD, 0, 0}, {0xCD, 0, 0xCD}, {0, 0xCD, 0}, {0, 0xCD, 0xCD}, {0xCD, 0xCD, 0}, {0xCD, 0xCD, 0xCD},
    {0, 0, 0}, {0, 0, 0xFF}, {0xFF, 0, 0}, {0xFF, 0, 0xFF}, {0, 0xFF, 0}, {0, 0xFF, 0xFF}, {0xFF, 0xFF, 0}, {0xFF, 0xFF, 0xFF} };
static const uint8_t c64_rgb[16][3] = {      /* as VICE 3.10 shows them by default */
    {0, 0, 0}, {255, 255, 255}, {175, 60, 88}, {126, 243, 214}, {170, 64, 245}, {98, 213, 50},
    {44, 61, 236}, {255, 255, 70}, {183, 99, 30}, {119, 83, 0}, {238, 123, 149}, {98, 98, 98},
    {148, 148, 148}, {183, 255, 134}, {115, 133, 255}, {205, 205, 205} };

/* dither: table 0 even row, 1 even row lower line, 2 odd row, 3 odd row lower
 * line in The Hobbit; Fellowship's 0-1 are for odd rows, 2-3 for even ones */
#define PAT(t, c) rb(profile->dither + 0x10 * (t) + (c))
#define EXPAND(n) rb(profile->dither + 0x40 + (n))   /* nibble -> doubled bits */
#define EMASK(n)  rb(profile->dither + 0x50 + (n))
#define PMASK(n)  rb(profile->dither + 0x60 + (n))
#define PKEEP(n)  rb(profile->dither + 0x64 + (n))

static int entry_size(void) { return profile->pictures == PIC_C64 ? 4 : 6; }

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
    int k = entry_size();
    for (uint32_t i = 0; index_ && i + k <= nindex && index_[i] != 0xFF; i += k)
        if (index_[i] == n) return (int)i;
    return -1;
}

/* read up to len bytes of the picture at index entry i into pic[]: how many, or 0 */
static int load(int i, int len)
{
    uint32_t off = (uint32_t)index_[i + 1] << 16 | index_[i + 2] << 8 | index_[i + 3];
    FILE *f = fopen(datapath, "rb");
    if (!f) return 0;
    if (len > (int)sizeof pic) len = sizeof pic;
    if (fseek(f, base + off, SEEK_SET)) len = 0;
    else len = (int)fread(pic, 1, len, f);
    fclose(f);
    return len;
}

/* ---- The Hobbit and The Shadows of Mordor ---- */

#define RB (profile->cells_w * 2)         /* bytes in a row of the Mac's bitmap (0x3C) */

static void cell_fill(int cx, int cy, int c)          /* FUN_0001903e */
{
    int o = cx * 2 + cy * 16 * RB;
    for (int r = 0; r < 8; r++, o += 2 * RB) {
        int t = (r & 1) * 2;
        bitmap[o] = bitmap[o + 1] = PAT(t, c);
        bitmap[o + RB] = bitmap[o + RB + 1] = PAT(t + 1, c);
    }
}

static void cell_row(int cx, int cy, int r, int bits, int c)   /* FUN_00019142 */
{
    int o = cx * 2 + r * 2 * RB + cy * 16 * RB, t = (r & 1) * 2;
    uint8_t m1 = EXPAND(bits >> 4 & 15), m2 = EXPAND(bits & 15);
    uint8_t k1 = EMASK(bits >> 4 & 15), k2 = EMASK(bits & 15);
    bitmap[o] = (PAT(t, c) & m1) | (k1 & bitmap[o]);
    bitmap[o + RB] = (PAT(t + 1, c) & m1) | (k1 & bitmap[o + RB]);
    bitmap[o + 1] = (PAT(t, c) & m2) | (k2 & bitmap[o + 1]);
    bitmap[o + RB + 1] = (PAT(t + 1, c) & m2) | (k2 & bitmap[o + RB + 1]);
}

static void plot(int x, int y, int c)     /* FUN_000193a4 */
{
    int o = x / 4 + y * 2 * RB, t = (y & 1) * 2;
    if (o + RB >= 16 * RB * profile->cells_h) return;
    bitmap[o] = (PAT(t, c) & PMASK(x & 3)) | (PKEEP(x & 3) & bitmap[o]);
    bitmap[o + RB] = (PAT(t + 1, c) & PMASK(x & 3)) | (PKEEP(x & 3) & bitmap[o + RB]);
}

static int draw_spectrum(int i)           /* FUN_00018e04 + FUN_00018f52 */
{
    int len = index_[i + 4] << 8 | index_[i + 5];
    if (len > (int)sizeof pic || load(i, len) != len) return 0;
    int p = 0, w = profile->cells_w * 8, h = profile->cells_h * 8;
    for (int cy = 0; cy < profile->cells_h; cy++)
        for (int cx = 0; cx < profile->cells_w; cx++) {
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
                    colour[(cy * 8 + r) * w + cx * 8 + b] = rows[r] & (0x80 >> b) ? ink : paper;
        }
    for (; p + 3 <= len; p += 3) {
        int c = pic[p] & 15, x = pic[p + 1], y = pic[p + 2];
        plot(x, y, c);
        if (x < w && y < h) colour[y * w + x] = c;
    }
    shown = (struct picture){ w, h, colour, spectrum_rgb, 2 * w, 2 * h, bitmap };
    return 1;
}

/* ---- The Fellowship of the Ring ---- */

/* paint the 4 Mac pixels of mask (F0 or 0F) at o, and the line below, in colour c */
static void c64_paint(int odd_row, int o, int mask, int c)    /* FUN_0001956a */
{
    int t = odd_row ? 0 : 2;
    bitmap[o] |= mask & PAT(t, c);
    bitmap[o + 0x30] |= mask & PAT(t + 1, c);
}

static int draw_c64(int i)                /* FUN_0001910e + FUN_0001925a */
{
    int len = load(i, sizeof pic);
    int ntiles = len ? (pic[0] ? pic[0] : 256) : 0;
    const uint8_t *shared = pic + 1, *tiles = pic + 4, *map = tiles + 8 * ntiles, *cols = map + 480;
    if (!len || cols + 240 > pic + len) return 0;
    memset(bitmap, 0, sizeof bitmap);
    for (int cell = 0; cell < 480; cell++) {
        int cx = cell % 24, cy = cell / 24, tile = map[cell];
        int c3 = cell & 1 ? cols[cell >> 1] & 15 : cols[cell >> 1] >> 4;
        for (int r = 0; r < 8; r++) {
            int bits = tile < ntiles ? tiles[8 * tile + r] : 0, y = cy * 8 + r;
            for (int k = 0; k < 4; k++) {      /* FUN_00019404 / FUN_000194a2 */
                int v = bits >> (6 - 2 * k) & 3, c = v == 3 ? c3 : shared[v] & 15;
                if (v == 0 && cy == 19) c = 1; /* the last row leaves 0 unpainted (white) */
                else c64_paint(r & 1, cx * 2 + (k >> 1) + y * 0x60, k & 1 ? 0x0F : 0xF0, c);
                colour[y * 192 + cx * 8 + 2 * k] = colour[y * 192 + cx * 8 + 2 * k + 1] = c;
            }
        }
    }
    shown = (struct picture){ 192, 160, colour, c64_rgb, 384, 320, bitmap };
    return 1;
}

/* ---- The Crack of Doom ---- */

#define MAC_W 352
#define MAC_H 304

static int draw_mac(int i)                /* FUN_00018efe */
{
    int len = index_[i + 4] << 8 | index_[i + 5];
    if (len > (int)sizeof pic || load(i, len) != len) return 0;
    int n = MAC_W / 8 * MAC_H, o = 0;
    for (int p = 0; p < len && o < n; ) {
        int k = pic[p++];
        if (k < 0x80) {
            k++;
            if (p + k > len || o + k > n) return 0;
            memcpy(bitmap + o, pic + p, k);
            p += k;
        } else {
            k = 0x101 - k;
            if (p >= len || o + k > n) return 0;
            memset(bitmap + o, pic[p++], k);
        }
        o += k;
    }
    memset(bitmap + o, 0, n - o);
    shown = (struct picture){ MAC_W / 2, MAC_H / 2, NULL, NULL, MAC_W, MAC_H, bitmap };
    return 1;
}

static int draw(int i)
{
    switch (profile->pictures) {
    case PIC_SPECTRUM: return draw_spectrum(i);
    case PIC_C64: return draw_c64(i);
    default: return draw_mac(i);
    }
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


/* write the picture last drawn (room n) to dir as roomNN.png and roomNN-mac.png */
void picture_save(const char *dir, int n)
{
    static uint8_t raw[320 * 61];
    uint8_t plte[16 * 3];
    char path[1024];
    if (!shown.mono) return;
    uint8_t *q = raw;
    if (shown.pixels) {
        for (int y = 0; y < shown.h; y++) {       /* colour: 4-bit palette */
            const uint8_t *row = shown.pixels + y * shown.w;
            *q++ = 0;
            for (int x = 0; x < shown.w; x += 2) *q++ = row[x] << 4 | row[x + 1];
        }
        memcpy(plte, shown.rgb, sizeof plte);
        snprintf(path, sizeof path, "%s/room%02d.png", dir, n);
        write_png(path, shown.w, shown.h, 4, 3, plte, 16, raw, q - raw);
        q = raw;
    }
    int bw = shown.mono_w / 8;
    for (int y = 0; y < shown.mono_h; y++) {      /* the Mac's bitmap: 1 = black */
        *q++ = 0;
        for (int x = 0; x < bw; x++) *q++ = ~shown.mono[y * bw + x];
    }
    snprintf(path, sizeof path, "%s/room%02d-mac.png", dir, n);
    write_png(path, shown.mono_w, shown.mono_h, 1, 0, NULL, 0, raw, q - raw);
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
    if (draw(i)) platform_picture(n, &shown);
}
