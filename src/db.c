/* Mac Hobbit 1.1 port: database loading, heap, dynamic strings, contexts.
 * Each function definition is followed by its name in the decompilation (jt_NN =
 * jump-table entry NN, f_XXXXX = FUN_000XXXXX, the function at that address). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mem.h"
#include "hobbit.h"

uint8_t M[MEMSIZE];

/* ---- startup: CODE 1/2 constants, CODE 256 globals, relocations ---- */

static void load_file(const char *dir, const char *name, addr at, long max)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "cannot open %s\n", path); exit(1); }
    long n = fread(M + at, 1, max, f);
    fclose(f);
    if (n <= 0) { fprintf(stderr, "cannot read %s\n", path); exit(1); }
}

/* the words the program looks up in the dictionary (all four games have these
 * in CODE 1, in this order) */
#define PROGRAM_WORDS "and\0but\0containing\0down\0east\0from\0north\0northeast\0" \
    "northwest\0of\0out\0someone\0south\0southeast\0southwest\0the\0to\0up\0west\0you\0your"

/* CODE 257 lists the globals that hold pointers: group 1 relative to A5, group 2
 * relative to the start of CODE 1's code (+4 past the segment header). Each
 * group is a count (minus one) followed by A5-relative longs. */
void mem_init(const char *resdir)
{
    profile = identify_game(resdir);
    if (!profile) fatal("These files aren't from a game this program knows "
                        "(The Hobbit 1.1, The Fellowship of the Ring parts 1 and 2,\n"
                        "The Shadows of Mordor, The Crack of Doom).");
    memset(M, 0, sizeof M);
    static const char consts[] = ".\n\0\n\0" PROGRAM_WORDS;
    memcpy(M + CONSTS, consts, sizeof consts);
    load_file(resdir, "CODE_1.bin", 0x10000, 0x7000);
    load_file(resdir, "CODE_2.bin", 0x17000, 0x6000);
    load_file(resdir, "CODE_256.bin", A5 - profile->globals, profile->globals);
    uint8_t rel[256];
    char path[1024];
    snprintf(path, sizeof path, "%s/CODE_257.bin", resdir);
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "cannot open %s\n", path); exit(1); }
    size_t n = fread(rel, 1, sizeof rel, f);
    fclose(f);
    size_t p = 0;
    static const uint32_t base[2] = { A5, 0x10004 };
    for (int g = 0; g < 2 && p + 4 <= n; g++) {
        int32_t cnt = rel[p] << 24 | rel[p+1] << 16 | rel[p+2] << 8 | rel[p+3];
        p += 4;
        for (int i = 0; i <= cnt && p + 4 <= n; i++, p += 4) {
            int32_t off = rel[p] << 24 | rel[p+1] << 16 | rel[p+2] << 8 | rel[p+3];
            addr a = A5 + off;
            wl(a, rl(a) + base[g]);
        }
    }
}

/* ---- the actor table: 12 big-endian bytes per actor in the file ---- */

void actors_from_bytes(const uint8_t *p)
{
    for (int i = 0; i < game->n_actors; i++, p += 12) {
        struct actor *a = &game->actors[i];
        a->obj = p[0];
        a->pad = p[1];
        a->ctx = p[2] << 8 | p[3];
        a->react = p[4] << 8 | p[5];
        a->turn = p[6] << 8 | p[7];
        a->fail = p[8] << 8 | p[9];
        a->main = p[10] << 8 | p[11];
    }
}

void actors_to_bytes(uint8_t *p)
{
    for (int i = 0; i < game->n_actors; i++, p += 12) {
        const struct actor *a = &game->actors[i];
        uint16_t v[5] = { a->ctx, a->react, a->turn, a->fail, a->main };
        p[0] = a->obj;
        p[1] = a->pad;
        for (int k = 0; k < 5; k++) { p[2 + 2 * k] = v[k] >> 8; p[3 + 2 * k] = v[k]; }
    }
}

/* ---- random numbers ---- */

void rng_step(void)  /* jt_02 */
{
    uint32_t x = game->rng;
    if (CRACK) {                          /* tests the top bit before the shift */
        game->rng = x & 0x80000000u ? x << 1 : (x << 1) ^ 0xAF;
        return;
    }
    x <<= 1;
    if (!(x & 0x80000000u)) x ^= 0xAF;
    game->rng = x;
}

/* random number below n (unsigned remainder, as the 68000 runtime's divide) */
uint16_t random_below(int16_t n)  /* jt_01 */
{
    rng_step();
    if (n == 0) return 0;
    return game->rng % (uint32_t)(int32_t)n;
}

/* ---- offsets ---- */

addr off2ptr(uint16_t off) { return off ? game->base + (int16_t)off : 0; }  /* jt_03 */
uint16_t ptr2off(addr p)  { return p ? p - game->base : 0; }  /* jt_04 */

/* ---- heap (3000 bytes at G_HEAP; blocks: size word, next/free word) ---- */

void heap_init(void)  /* f_10386 */
{
    game->heap_free = 2;
    ww(game->heap + 2, 0xBB6);
    ww(game->heap + game->heap_free + 2, 0xFFFF);
}

static addr heap_alloc(int16_t n)  /* f_10404 */
{
    addr h = game->heap;
    int16_t prev = -1, cur = game->heap_free, blk;
    if (n < 4) n = 4;
    else if (n & 1) n++;
    while (cur != -1 && (uint16_t)(sw(h + cur) - 2) < (uint16_t)n) {
        prev = cur;
        cur = sw(h + cur + 2);
    }
    if (cur == -1) fatal("OUT OF MEMORY");
    blk = cur;
    if ((uint16_t)(sw(h + cur) - n - 2) > 3) {
        ww(h + cur, sw(h + cur) - n - 2);
        blk = sw(h + cur) + cur;
        ww(h + blk + 2, rw(h + cur + 2));
        ww(h + cur + 2, blk);
        ww(h + blk, n + 2);
        prev = cur;
    }
    if (prev == -1) game->heap_free = rw(h + blk + 2);
    else ww(h + prev + 2, rw(h + blk + 2));
    return h + blk + 2;
}

void heap_free(addr p)  /* jt_07 */
{
    if (!p) return;
    addr h = game->heap;
    int16_t b = p - h - 2, prev = -1, cur = game->heap_free, nxt;
    if (b < 0 || b > 2999) fatal("Fatal ERROR - trying to free a bad block.");
    while (cur != -1 && cur <= b) { prev = cur; cur = sw(h + cur + 2); }
    nxt = cur;
    if (prev == -1) { ww(h + b + 2, game->heap_free); game->heap_free = b; }
    else if ((int16_t)(sw(h + prev) + prev) == b) {
        ww(h + prev, sw(h + b) + sw(h + prev));
        b = prev;
    } else {
        ww(h + b + 2, rw(h + prev + 2));
        ww(h + prev + 2, b);
    }
    if (nxt == -1) ww(h + b + 2, 0xFFFF);
    else {
        ww(h + b + 2, nxt);
        if ((int16_t)(sw(h + b) + b) == nxt) {
            ww(h + b + 2, rw(h + nxt + 2));
            ww(h + b, sw(h + nxt) + sw(h + b));
        }
    }
}

static addr heap_grow(addr p, int16_t n)  /* f_103b8 */
{
    int16_t have = sw(p - 2) - 2;
    if (have < n) {
        addr q = heap_alloc(n + 4);
        memmove(M + q, M + p, have);
        heap_free(p);
        p = q;
    }
    return p;
}

/* allocate (p == 0) or grow */
addr heap_realloc(addr p, int16_t n) { return p ? heap_grow(p, n) : heap_alloc(n); }  /* jt_08 */

/* ---- dynamic strings: 2-byte length (including itself), then bytes ---- */

addr str_append(addr s, int16_t c)        /* jt_05: append a byte */
{
    int16_t n = s ? rw(s) + 1 : 3;
    addr r = heap_realloc(s, n);
    wb(r + n - 1, c);
    ww(r, n);
    return r;
}

void str_remove(addr s, int16_t c)      /* f_10242: remove the first occurrence of a byte */
{
    if (!s) return;
    int16_t n = sw(s), i = 2;
    do {
        if (rb(s + i) == (uint8_t)c) {
            for (; i < n - 1; i++) wb(s + i, rb(s + i + 1));
            ww(s, n - 1);
            return;
        }
        i++;
    } while (i != n);
}

void str_drop_last(addr s) { if (s) ww(s, rw(s) - 1); }   /* f_102b8: drop the last byte */

addr str_append_terminated(addr s, int16_t c)        /* jt_06: replace the terminator: append c, then 0 */
{
    str_drop_last(s);
    s = str_append(s, c & 0xFF);
    return str_append(s, 0);
}

uint16_t str_index(addr s, int16_t c)  /* f_10330: index of a byte, or FF */
{
    if (s && CRACK) {                     /* Crack's searches from the end: the last one */
        for (int16_t i = rw(s) - 3; i >= 0; i--)
            if (rb(s + 2 + i) == (uint8_t)c) return i & 0xFF;
    } else if (s) {
        addr q = s + 2;
        for (uint16_t i = 0; (int16_t)i < (int16_t)(rw(s) - 2); i++, q++)
            if (rb(q) == (uint8_t)c) return i & 0xFF;
    }
    return 0xFF;
}

/* ---- loading (FUN_00010824) ---- */

static FILE *dataf;

static uint32_t rd32(void)
{
    uint8_t b[4];
    if (fread(b, 1, 4, dataf) != 4) fatal("Can't read Data File");
    return (uint32_t)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3];
}

static uint32_t rd_len(void)              /* a length or count: a word in The Crack of Doom */
{
    if (!CRACK) return rd32();
    uint8_t b[2];
    if (fread(b, 1, 2, dataf) != 2) fatal("Can't read Data File");
    return b[0] << 8 | b[1];
}

/* FUN_000107e0: read n bytes (n = -1: a length-prefixed block) */
static uint16_t read_block(addr at, int32_t n)  /* f_107e0 */
{
    if (n == -1) n = rd_len();
    if (n && fread(M + at, 1, n, dataf) != (size_t)n) fatal("Can't read Data File");
    return n;
}

static void db_advance(int16_t n, int16_t pad)  /* f_10790 */
{
    game->db_top += n;
    if (game->db_top & 1) game->db_top += pad;
    if (game->db_top > 31999) fatal("No data base space");
}

#define DBNEXT() (game->db + game->db_top)

void db_load(const char *path)  /* f_10824 */
{
    dataf = fopen(path, "rb");
    if (!dataf) fatal("Can't open Data File");
    fseek(dataf, rd32(), SEEK_SET);           /* jt_45: header gives the start */
    addr db = game->db;
    game->db_top = 0;
    game->letters = db;
    game->suffixes = db + 0x36;
    game->abbrevs = db + 0x72;
    game->base = db + 0xB1;
    db_advance(read_block(db, -1), 0);
    game->code = DBNEXT();
    db_advance(read_block(game->code, -1), 1);
    game->verbs = DBNEXT(); game->verb_index = game->verbs;
    db_advance(read_block(game->verbs, -1), 1);
    game->n_verbs = rw(game->verb_index) >> 1;
    game->rooms = DBNEXT(); game->room_index = game->rooms;
    game->room_len = read_block(game->rooms, -1);
    db_advance(game->room_len, 1);
    game->objs = DBNEXT(); game->obj_index = game->objs;
    game->obj_len = read_block(game->objs, -1);
    db_advance(game->obj_len, 1);
    game->n_objs = rw(game->obj_index) >> 1;
    game->heap = DBNEXT();
    db_advance(3000, 0);
    game->n_actors = rd_len();
    game->code_len = rd_len();
    uint8_t raw[12 * MAX_ACTORS];
    uint32_t len = rd_len();
    if (len > sizeof raw || game->n_actors > MAX_ACTORS || fread(raw, 1, len, dataf) != len)
        fatal("Bad actor table");
    actors_from_bytes(raw);
    /* The Hobbit and Fellowship: V_END_SIGNATURE..V_SUBJECT; Shadows has no
       ending signatures and one variable of its own */
    static const int8_t shadows_vars[] = { V_FIRST_THING, V_SIGNATURE, V_PLAYER, V_RESTORE,
        V_SAVE, V_LIGHTS, V_RESTORED, V_SHOW_ALL, V_SUBJECT };
    for (int i = 0; i < (SHADOWS ? 9 : V_SUBJECT + 1); i++)
        game->var[SHADOWS ? shadows_vars[i] : i] = off2ptr(rd32());
    db_advance(0, 1);
    game->action_table = DBNEXT();
    int16_t n = read_block(game->action_table, -1);
    db_advance(n, 0);
    for (int i = 0; i < n / 4; i++)
        wl(game->action_table + 4 * i, off2ptr(rw(game->action_table + 4 * i + 2)));
    fclose(dataf);
}

/* FUN_00010bc8 / FUN_00010c38: look up the words the program needs */
static uint16_t word_offset(addr word)  /* f_10bc8 */
{
    addr p = dict_lookup(word);
    if (!p) {
        fprintf(stderr, "Can't find <%s> in the dictionary\n", (const char *)(M + word));
        game->db_errors++;
    }
    return ptr2off(p);
}

void lookup_program_words(void)  /* f_10c38 */
{
    /* the word strings (in CODE 1 at 0x10d64..0x10ddc; mem_init copies them) */
    int16_t *dst[] = { &game->w_and, &game->w_but, &game->w_containing, &game->w_down,
        &game->w_east, &game->w_from, &game->w_north, &game->w_northeast, &game->w_northwest,
        &game->w_of, &game->w_out, &game->w_someone, &game->w_south, &game->w_southeast,
        &game->w_southwest, &game->w_the, &game->w_to, &game->w_up, &game->w_west,
        &game->w_you, &game->w_your };
    addr w = CSTR_WORDS;
    for (unsigned i = 0; i < sizeof dst / sizeof *dst; i++, w += strlen((char *)M + w) + 1)
        *dst[i] = word_offset(w);
}

/* ---- save / restore (ui_save_game / ui_restore_game): the state is the database's mutable parts ---- */

/* The Mac's save file: the 5-byte signature, the objects, rooms, block 1 and
 * heap (with the free list in its first word), then the actor table. */
static int save_parts(FILE *f, int write)
{
    struct { addr a; uint32_t n; } part[] = {
        { game->var[V_SIGNATURE], 5 }, { game->objs, game->obj_len },
        { game->rooms, game->room_len }, { game->code, game->code_len },
        { game->heap, 3000 } };
    uint8_t raw[12 * MAX_ACTORS];
    size_t na = game->n_actors * 12;
    for (unsigned i = 0; i < sizeof part / sizeof *part; i++) {
        if (i == 4 && write) ww(game->heap, game->heap_free);
        size_t k = write ? fwrite(M + part[i].a, 1, part[i].n, f) : fread(M + part[i].a, 1, part[i].n, f);
        if (k != part[i].n) return 0;
        if (i == 4 && !write) game->heap_free = sw(game->heap);
    }
    if (write) {
        actors_to_bytes(raw);
        return fwrite(raw, 1, na, f) == na;
    }
    if (fread(raw, 1, na, f) != na) return 0;
    actors_from_bytes(raw);
    return 1;
}

int game_save(const char *name)
{
    FILE *f = fopen(name, "wb");
    if (!f) return 0;
    int ok = save_parts(f, 1);
    fclose(f);
    return ok;
}

int game_restore(const char *name)
{
    FILE *f = fopen(name, "rb");
    if (!f) return 0;
    uint8_t sig[5];
    int ok = fread(sig, 1, 5, f) == 5 && memcmp(sig, M + game->var[V_SIGNATURE], 5) == 0;
    if (ok) {
        fseek(f, 0, SEEK_SET);
        ok = save_parts(f, 0);
    }
    fclose(f);
    if (ok && SHADOWS) set_var_byte(V_RESTORED, 0);   /* Shadows' jt_54 */
    return ok;
}

/* ---- endings (The Fellowship of the Ring) ----
 * At its end part 1 saves the state of a list of objects (the hobbits and what
 * they carry), and part 2 can start from that file: opcodes 0x162 and 0x163,
 * which do nothing in The Hobbit. The list is a dynamic string of object
 * numbers, ending with a 0. The file holds the V_END_SIGNATURE variable's 5
 * bytes, then for each object 3 bytes: where it is (a room, or the position in
 * the list of the object it is in), its flags and status; and unless it is an
 * alias 4 more, bytes 5, 6, 8 and 10 of its record. */
int ending_write(const char *name, addr list)  /* Fellowship's jt_57 */
{
    uint8_t buf[400];
    int n = 0;
    for (addr p = list + 2; rb(p) && n + 7 <= (int)sizeof buf; p++) {
        int o = rb(p);
        addr r = OBJ(o);
        buf[n++] = container_of(o) == 0xFF ? rb(r) : str_index(list, rb(r));
        buf[n++] = rb(r + 1);
        buf[n++] = rb(r + 4);
        if (!is_alias(o)) {
            buf[n++] = rb(r + 5); buf[n++] = rb(r + 6);
            buf[n++] = rb(r + 8); buf[n++] = rb(r + 10);
        }
    }
    FILE *f = fopen(name, "wb");
    if (!f) return 0;
    int ok = fwrite(M + game->var[V_END_SIGNATURE], 1, 5, f) == 5 && fwrite(buf, 1, n, f) == (size_t)n;
    return fclose(f) == 0 && ok;
}

/* 1 loaded, 0 can't read the file, -1 not an ending this game starts from */
int ending_read(const char *name, addr list)  /* Fellowship's jt_58 */
{
    FILE *f = fopen(name, "rb");
    if (!f) return 0;
    uint8_t sig[5], b[4];
    int ok = fread(sig, 1, 5, f) == 5;
    if (ok && memcmp(sig, M + game->var[V_START_SIGNATURE], 5) != 0) ok = -1;
    for (addr p = list + 2; ok == 1 && rb(p); p++) {
        int o = rb(p);
        addr r = OBJ(o);
        if (fread(b, 1, 3, f) != 3) { ok = 0; break; }
        wb(r + 1, (b[1] & OF_RELATION) + (rb(r + 1) & ~OF_RELATION));
        if (b[1] & OF_IN_ROOM) move_to_room(o, b[0]);
        else move_into_object(o, rb(list + 2 + b[0]));
        wb(r + 1, b[1]);
        wb(r + 4, b[2]);
        if (!is_alias(o)) {
            if (fread(b, 1, 4, f) != 4) { ok = 0; break; }
            wb(r + 5, b[0]); wb(r + 6, b[1]); wb(r + 8, b[2]); wb(r + 10, b[3]);
        }
    }
    fclose(f);
    return ok;
}
