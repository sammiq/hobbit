/* Mac Hobbit 1.1 port: dictionary, words and the token-string printer
 * (FUN_00019a88..print_cstr in CODE 2, print_word/print_char/FUN_00013740 in CODE 1).
 * See docs/internals.md. */
#include <string.h>
#include "mem.h"
#include "hobbit.h"


/* ---- dictionary ---- */

/* decode the entry at p into the word buffer; returns the next entry */
addr dict_decode_entry(addr p)  /* f_19a88 */
{
    addr q = p + 2;
    uint16_t pos = rb(p + 1) >> 4;
    int16_t shift = 11;
    for (int n = rb(p + 1) & 0xF; n > 0; n--) {
        uint8_t c = ((rw(q) >> (shift & 0x3F)) & 0x1F) + 0x60;
        if (c == '{') c = '\'';
        if (c == '|') c = '-';
        wb(WORDBUF + pos, c);
        int16_t s = shift - 5;
        if (s < 4) { s = shift + 3; q++; }
        shift = s;
        pos++;
    }
    if (shift != 11) q++;
    wb(WORDBUF + pos, 0);
    return q;
}

static int16_t clen(addr s) { int16_t n = 0; while (rb(s + n)) n++; return n; }

static int16_t common_prefix(addr a, addr b)    /* f_19d1a: common prefix */
{
    int16_t n = 0;
    while (rb(a + n) == rb(b + n) && rb(a + n) && rb(b + n)) n++;
    return n;
}

static void append_suffix_text(addr dst, addr suf, int16_t n)  /* f_19d5e */
{
    addr last = dst, p;
    do { last = dst; dst = last + 1; } while (op_byte(dst));
    p = dst;
    if (rb(suf) == '\b') { suf++; n--; p = last; }
    for (; n > 0; n--) wb(p++, rb(suf++));
    wb(p, 0);
}

int add_suffix(addr entry, addr buf)           /* jt_57: add the entry's suffix */
{
    uint16_t s = rb(entry) & 0xF;
    if (s != 0xF) append_suffix_text(buf, game->suffixes + s * 4, 4);
    return s != 0xF;
}

static int16_t match_with_suffix(addr buf, addr word)  /* f_19c76 */
{
    int16_t n = common_prefix(buf, word);
    if (n != 0 && n != game->word_len) {
        int16_t len = clen(buf);
        uint8_t last = rb(buf + len - 1);
        int16_t r = 0;
        if (add_suffix(game->dict_entry, buf)) {
            r = common_prefix(buf, word);
            wb(buf + len, 0);
            wb(buf + len - 1, last);
        }
        if (r == game->word_len) n = r;
    }
    return n;
}

static int entry_class(addr p) { return (rb(p) >> 4) + 1; }  /* f_19e60 */

/* look up a word (lower case, NUL-terminated at M[word]); entry or 0 */
addr dict_lookup(addr word)  /* jt_56 */
{
    int16_t k = (rb(word) & 0x1F) - 1;
    addr result = 0;
    game->dict_p = off2ptr(rw(game->letters + k * 2));
    if (!game->dict_p) { game->dict_p = 0; return 0; }
    do { k++; game->dict_end = off2ptr(rw(game->letters + k * 2)); } while (!game->dict_end);
    game->word_len = clen(word);
    int16_t best = 0;
    int amb = 0;
    do {
        game->dict_entry = game->dict_p;
        game->dict_p = dict_decode_entry(game->dict_p);
        if (entry_class(game->dict_entry) != 0x10) {
            int16_t n = match_with_suffix(WORDBUF, word);
            if (n < best) break;
            if (best < n) {
                result = game->dict_entry;
                amb = 0;
                best = n;
                if (n == game->word_len && clen(WORDBUF) <= n) return game->dict_entry;
            } else
                amb = 1;
        }
    } while (game->dict_p < game->dict_end);
    if ((best < 5 && best != game->word_len) || amb) result = 0;
    return result;
}

addr dict_word(uint16_t off)                  /* jt_58: decode the word at an offset */
{
    uint16_t a = 0;
    int16_t i = 0;
    while (a <= off) {
        if (a) game->dict_p = off2ptr(a);
        a = rw(game->letters + i * 2);
        i++;
    }
    game->dict_end = off2ptr(off);
    do {
        game->dict_entry = game->dict_p;
        game->dict_p = dict_decode_entry(game->dict_p);
    } while (game->dict_entry != game->dict_end);
    return WORDBUF;
}

int16_t word_class(int16_t ref) { return entry_class(off2ptr(ref & 0x1FFF)); }   /* jt_59: word class */

static int is_word_token(addr p) { return rb(p) > 0x5F; }  /* f_19e9c */

uint16_t word_ref_at(addr p)                    /* jt_5A: word reference at p (1 or 2 bytes) */
{
    if (!(rb(p) & 0x80)) return rw(game->abbrevs + (uint16_t)(rb(p) - 0x60) * 2);
    return rw(p) & 0x7FFF;
}

/* ---- the text call stack ---- */

static void text_push(void)  /* f_19f22 */
{
    game->text_depth++;
    game->text_stack = heap_realloc(game->text_stack, game->text_depth * 4);
    wl(game->text_stack + (game->text_depth - 1) * 4, 0);
}

void text_stack_free(void)  /* f_19f56 */
{
    heap_free(game->text_stack);
    game->text_stack = 0;
    game->text_depth = 0;
}

/* step over one item */
addr text_skip(addr p, int16_t mode)  /* f_19f70 */
{
    uint8_t b = rb(p);
    if (b & 0x80) return p + 2;
    uint16_t c = b;
    if ((game->stop_at & 0x7F) == c && b && !game->in_synonyms) c = 0x1E;
    switch (c) {
    case 7:
        text_push();
        wl(game->text_stack + (game->text_depth - 1) * 4, p + 3);
        /* fall through */
    case 6:
        return p + (int16_t)rw(p + 1) + 1;
    default:
        return p + 1;
    case 0xB:                              /* (a number; not in Shadows) */
        if (SHADOWS) return p + 1;
        /* fall through */
    case 10: case 0x11: case 0x12: case 0x13: case 0x14: case 0x15:
        return p + 2;
    case 0xF:
        return dict_decode_entry(p);
    case 0x1C: case 0x1F:
        if ((mode & 0x3F) != 0 && (mode & 0x3F) != 2 &&
            (game->text_depth == 0 || rl(game->text_stack + (game->text_depth - 1) * 4) == 0))
            return p + 1;
        /* fall through */
    case 0x1D: case 0x1E:
        if (game->text_depth == 0) p = 0;
        else {
            game->text_depth--;
            p = rl(game->text_stack + game->text_depth * 4);
        }
        if (game->text_depth == 0) text_stack_free();
        return p;
    }
}

/* ---- printing ---- */

static void print_item(void);

static void text_skip_alternative(void)                 /* f_1a0d0: skip one item (enter a 6/7 block) */
{
    addr p = game->text_p;
    if (rb(p) == 6 || rb(p) == 7) game->text_p = p + 3;
    else game->text_p = text_skip(p, game->text_mode);
}

void print_text(addr p)  /* jt_5B */
{
    game->to_str = 0;
    if (p) print_text_mode(p, 0);
}

uint8_t subject(void)                       /* jt_5C: the subject: actor, or an override */
{
    uint8_t c = game->actor;
    if (SHADOWS && c == 0) c = PLAYER;     /* object 0 acts for the player */
    if (rb(game->var[V_SUBJECT]) != 0xFF) c = rb(game->var[V_SUBJECT]);
    return c;
}

void print_text_mode(addr p, int16_t mode)  /* jt_5D */
{
    text_push();
    game->text_p = p;
    game->text_mode = mode;
    while (game->text_p) print_item();
}

static void print_name_keep(int16_t a1, int16_t obj, int16_t a3)  /* f_1a17a */
{
    uint32_t p = game->text_p;
    uint16_t m = game->text_mode;
    print_name(a1, obj & 0xFF, a3);
    game->text_p = p;
    game->text_mode = m;
}

static int end_synonyms(void)  /* f_1a506 */
{
    if (!game->in_synonyms) return 0;
    game->in_synonyms = 0;
    game->printing = game->saved_printing;
    return 1;
}

static void start_synonyms(void)  /* f_1a524 */
{
    game->in_synonyms = 1;
    game->saved_printing = game->printing;
    game->printing = 0;
}

static void print_word_ref(int16_t ref)  /* f_1a53c */
{
    int16_t cls = word_class(ref);
    if ((game->text_mode & 0x3F) == 2) {
        if ((game->text_mode & 0x80) && cls == 8) return;      /* no articles */
        if ((game->text_mode & 0x40) && cls == 4) ref |= 0x2000;   /* plural */
    }
    if (game->verb_suffix && cls == 3) ref |= 0x2000;   /* Shadows: "goes" */
    print_word(ref);
}

/* "if obj is the player: this, else that" (Shadows: if obj is object 0) */
static void print_conditional(int16_t obj)          /* f_1a5a6 */
{
    game->text_p += 1;
    if ((uint8_t)obj == (SHADOWS ? 0 : PLAYER)) { print_item(); text_skip_alternative(); }
    else { text_skip_alternative(); print_item(); }
}

static void print_item(void)  /* f_1a1b2 */
{
    addr p = game->text_p;
    if (is_word_token(p)) {
        print_word_ref(word_ref_at(p));
    } else if (rb(p) >= 0x20) {
        print_char(to_lower(rb(p)));
    } else {
        addr opa = game->opa, opb = game->opb;
        switch (rb(p)) {
        case 0: print_name_keep(1, subject(), 2); break;
        case 1: if (game->stop_at != 1 && op_byte(opa) != 0xFF) print_name_keep(1, op_byte(opa), 2); break;
        case 2: if (game->stop_at != 2 && op_byte(opb) != 0xFF) print_name_keep(1, op_byte(opb), 2); break;
        case 3: print_conditional(subject()); return;
        case 4: print_conditional(op_byte(opa)); return;
        case 5: print_conditional(op_byte(opb)); return;
        case 9: print_name_keep(1, op_byte(opa), 0x42); break;
        case 10: {
            int16_t n = random_below(rb(p + 1));
            game->text_p = p + n * 3 + 2;
            break;
        }
        case 0xB: if (!SHADOWS) print_number(rb(p + 1), 1); break;
        case 0xC: game->cap = 0; break;
        case 0xD: print_char('\n'); break;
        case 0xE: print_name_keep(1, subject(), 0x42); break;
        case 0xF: dict_decode_entry(p); print_cstr(WORDBUF); break;
        case 0x10: print_name_keep(1, op_byte(opb), 0x42); break;
        case 0x11: case 0x12:
            print_name_keep(0, rb(p + 1), rb(p) == 0x11 ? 2 : 1);
            if (game->to_str) game->str_dst = str_append_terminated(game->str_dst, rb(p + 1));
            break;
        case 0x13:
            print_word(game->w_to);      /* "to the" + direction */
            print_word(game->w_the);
            print_word(direction_word(rb(p + 1)));
            break;
        case 0x16: if (!end_synonyms()) start_synonyms(); break;
        case 0x1C: end_synonyms(); print_char('.'); break;
        case 0x1E: print_char('.');
            /* fall through */
        case 0x1D: if (game->text_mode == 0) print_char('\n');
            /* fall through */
        case 0x1F: end_synonyms(); break;
        }
    }
    game->text_p = text_skip(game->text_p, game->text_mode);
}

void print_cstr(addr s)                        /* jt_5E: print a C string */
{
    if (!game->printing) return;
    for (; rb(s); s++) print_char(rb(s));
}

void print_word(int16_t ref)                   /* jt_0F: print a word: " word" */
{
    uint16_t off = ref & 0x1FFF;
    if (!game->printing || !off) return;
    if (!CRACK || game->in_messages || !game->after_open) print_char(' ');
    if (ref & 0x4000) game->cap = 1;
    addr w = dict_word(off);
    if (ref & 0x2000) add_suffix(off2ptr(off), w);
    print_cstr(w);
}

void print_char(int16_t c)  /* jt_10 */
{
    addr t = game->xlat;
    if (t) {
        addr p = t + 2;
        for (int16_t n = rb(t + 1) - 2; n > 0; n -= 3, p += 3)
            if (rb(p) == (uint8_t)c && rb(p + 1) == '+') {
                output_char((int8_t)c);
                output_char((int8_t)rb(p + 2));
                return;
            }
    }
    output_char((int8_t)c);
}

uint8_t to_upper(uint8_t c) { return (c > 0x60 && c < 0x7B) ? c - 0x20 : c; }  /* jt_2B */
uint8_t to_lower(uint8_t c) { return (c > 0x40 && c < 0x5B) ? c + 0x20 : c; }  /* jt_2C */

/* output a character: capitalisation and word wrap */
void output_char(int16_t c)  /* f_13740 */
{
    if (!game->printing) return;
    uint8_t ch = c;
    if (CRACK) {
        /* a capital after . ? ! or an opening quote (one after a space), kept
           over anything but a closing quote; an opening "(" or quote also takes
           away the next word's space (print_word) */
        if ((game->ctype[(int8_t)ch + 1] & 3) && game->cap) {
            game->cap = 0;
            ch = to_upper(ch);
        }
        game->after_open = ch == '(' || (ch == '"' && game->last_out == ' ');
        game->cap = ch == '.' || ch == '?' || ch == '!' || (ch == '"' && game->after_open) ||
                    (ch != '"' && game->cap);
        game->last_out = ch == '\n' ? ' ' : ch;
    } else if (!(game->ctype[(int8_t)ch + 1] & 3) || !game->cap) {
        if (ch == '"' || ch == '.' || ch == '?' || ch == '!') game->cap = 1;
    } else {
        game->cap = 0;
        ch = to_upper(ch);
    }
    picture_text_char(ch);
    int16_t col = game->col, brk = game->brk;
    if (ch == '\b') col--;
    else if (ch == '\n') brk = col;
    else if (col != 0 || ch != ' ') {
        if (ch == ' ') brk = col;
        wb(LINE + col, ch);
        col++;
    }
    if (col == game->width || ch == '\n') {
        if (brk < 0) {
            if (ch == '\n') col--;
            wb(LINE + col, 0);
            output_text(LINE);
            col = 0;
        } else {
            if (col == brk) col++;
            wb(LINE + brk, 0);
            output_text(LINE);
            for (int16_t k = brk + 1; k < col; k++)
                wb(LINE + (k - brk - 1), rb(LINE + k));
            col = col - brk - 1;
            brk = -1;
        }
        output_text(CSTR_NL);
    }
    game->col = col;
    game->brk = brk;
}
