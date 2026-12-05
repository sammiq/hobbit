/* Mac Hobbit 1.1 port: input, tokenizer, parser and command compiler
 * (read_command..compile, FUN_0001b432..FUN_0001c62c in CODE 2).
 *
 * read_command (opcode 0x17B) reads a line into a dynamic string;
 * tokenize (0x17A) turns it into tokens: 3 bytes each, word class + word offset
 *   (class 0 end, 10 comma/"and", 11 full stop, 17 quote);
 * parse (0x179) matches the tokens against the verb texts (block 2) and builds
 *   a list of 20-byte nodes: +0 action<<7, +2/+3 operand types (1 A, 2 B;
 *   0x80 nested node, 0x40 shared), +4/+8 noun phrase or nested node, +C next,
 *   +10 previous. A noun phrase is a dynamic string of 2-byte word references
 *   ending in 1F;
 * compile (0x178) compiles the nodes into bytecode: one action instruction per
 *   node with FD inline-data operands, then E1 (return true).
 */
#include <stdio.h>
#include <string.h>
#include "mem.h"
#include "hobbit.h"


#define W_THE  game->w_the

/* ---- input ---- */

static int is_word_char(int16_t c)             /* f_1bb34: word character */
{
    return c == '\'' || c == '-' || (c > 0x2F && c < 0x3A) || (c > 0x60 && c < 0x7B);
}

static void put_in(uint8_t c)
{
    int16_t i = game->in_pos;
    wb(game->input + i, c);
    game->in_pos = i + 1;
}

static void add_full_stop(void)                 /* f_1bb74: end with a full stop */
{
    if (game->in_pos == 2 || rb(game->input + game->in_pos - 1) != '.') put_in('.');
}

int read_command(void)  /* jt_77 */
{
    char line[256];
    int got = read_line("> ", line, sizeof line);
    game->quote = 0;
    game->in_pos = 2;
    game->input = heap_realloc(0, 0x7C);
    addr in = game->input;
    /* Shadows waits for the first key with a time-out only while the player is a
       character (not object 0); a time-out then gives no command */
    if (SHADOWS && got < 0 && PLAYER != 0) {
        heap_free(in);
        return 0;
    }
    if (got < 0) {                        /* timed out: time passes */
        wb(in + 2, '.');
        wb(in + 3, 0);
        set_op_word(game->opa, ptr2off(in));
        return 0;
    }
    for (char *s = line;; s++) {
        uint8_t c = to_lower(*s ? *s : '\n');
        game->last_ch = c;
        if (c == '\n') {
            if (SHADOWS && game->in_pos == 2) {   /* nothing typed: no command */
                heap_free(in);
                return 0;
            }
            add_full_stop();
            if (game->quote) { put_in('"'); add_full_stop(); }
            wb(in + game->in_pos, 0);
            set_str_len(in, game->in_pos);
            game->prev_len = game->in_pos + 1;
            memcpy(M + PREVLINE, M + in, game->prev_len);
            break;
        }
        if (c == '@' && game->in_pos == 2 && game->prev_len > 0) {  /* repeat the last line */
            memcpy(M + in, M + PREVLINE, game->prev_len);
            break;
        }
        if ((c == '"' || c == ' ' || c == '.' || c == ',' || is_word_char(c)) && game->in_pos < 0x78) {
            if (c == '"') {
                if (game->quote) add_full_stop();
                game->quote = ~game->quote;
            }
            put_in(c);
        }
    }
    set_op_word(game->opa, ptr2off(in));
    return 1;
}

/* ---- tokenizer ---- */

static int next_token(void)  /* f_1bdca */
{
    addr in = game->input;
    while (rb(in + game->in_pos) == ' ') game->in_pos++;
    game->word_entry = 0;
    uint8_t c = rb(in + game->in_pos);
    int16_t type;
    if (c == 0 || c == '"' || c == ',' || c == '.') {
        type = c == 0 ? 0 : c == '"' ? 0x11 : c == ',' ? 10 : 0xB;
        game->in_pos++;
    } else {
        int16_t n = 0;
        do {
            wb(WORDTMP + n++, rb(in + game->in_pos));
            game->in_pos++;
        } while (is_word_char(rb(in + game->in_pos)) && n < 120);
        wb(WORDTMP + n, 0);
        game->word_entry = dict_lookup(WORDTMP);
        if (!game->word_entry) {              /* I DON'T KNOW THE WORD "X". */
            game->printing = 1;
            use_message_window();
            print_text(game->msg[MSG_UNKNOWN_WORD]);
            wb(WORDTMP + n++, '"');
            wb(WORDTMP + n, 0x1E);
            for (; n >= 0; n--) wb(WORDTMP + n, to_upper(rb(WORDTMP + n)));
            print_text(WORDTMP);
            type = 0xFF;
            use_main_window();
            update_visibility();
        } else
            type = (rb(game->word_entry) >> 4) + 1;
    }
    game->tok_type = type;
    return type != 0xFF;
}

static void add_token(int16_t word, int16_t type)  /* f_1bf5c */
{
    game->tokens = str_append(game->tokens, type);
    game->tokens = str_append(game->tokens, word >> 8);
    game->tokens = str_append(game->tokens, word & 0xFF);
}

void tokenize(void)  /* jt_78 */
{
    addr opa = game->opa, opb = game->opb;
    int16_t pos = 2, quote_at = -1;
    int art = 0, inquote = 0;
    game->input = off2ptr(op_word(opa));
    game->in_pos = 2;
    game->tokens = 0;
    for (;;) {
        if (!next_token()) goto fail;
        switch (game->tok_type) {
        case 3: case 0x11:
            inquote = 1;
            if (quote_at != -1) { wb(game->tokens + quote_at, TC_STOP); quote_at = -1; }
            art = 0;
            break;
        case 4: case 6:
            if (!art) { add_token(W_THE, 8); pos += 3; }
            /* fall through */
        case 8:
            art = 1;
            goto append;
        case 10: {
            uint16_t back;
            do {
                back = game->in_pos;
                if (!next_token()) goto fail;
            } while (game->tok_type == 10);
            if (game->tok_type == 0xB) { inquote = 0; quote_at = -1; art = 0; break; }
            if (inquote) quote_at = pos;
            game->tok_type = 10;
            game->in_pos = back;
            game->word_entry = off2ptr(game->w_and);   /* "and" */
            art = 0;
            break;
        }
        case 0xB:
            inquote = 0;
            quote_at = -1;
            art = 0;
            break;
        default:
            art = 0;
            break;
        }
append:
        add_token(ptr2off(game->word_entry), game->tok_type);
        pos += 3;
        if (game->tok_type == 0) {
            heap_free(off2ptr(op_word(opa)));
            set_op_byte(opa, 1);
            set_op_word(opb, ptr2off(game->tokens));
            return;
        }
    }
fail:
    heap_free(off2ptr(op_word(opa)));
    heap_free(game->tokens);
    set_op_byte(opa, 0);
}

/* ---- parser ---- */

static void node_new(void)                 /* f_1b432: new node */
{
    addr n = heap_realloc(0, NODE_SIZE);
    game->node = n;
    for (int k = 0; k < NODE_SIZE; k++) wb(n + k, 0);
}

void nodes_free(addr n)                        /* jt_76: free a node list */
{
    while (n) {
        if (!(node_type(n, 0) & NT_SHARED)) { if (node_type(n, 0) & NT_NESTED) nodes_free(node_val(n, 0)); else heap_free(node_val(n, 0)); }
        if (!(node_type(n, 1) & NT_SHARED)) { if (node_type(n, 1) & NT_NESTED) nodes_free(node_val(n, 1)); else heap_free(node_val(n, 1)); }
        addr next = node_next(n);
        heap_free(n);
        n = next;
    }
}

static int token_matches(addr tok, addr p)      /* f_1b7c4: does the token match the template word? */
{
    uint16_t w = tok_word(tok) & 0x1FFF;
    if (w == (word_ref_at(p) & 0x1FFF)) return 1;
    return word_ref_at(p) == W_THE && tok_class(tok) == TC_ARTICLE;
}

static void attach_quoted(void)                 /* f_1b82c: attach the quoted command */
{
    addr n = game->pending;
    if (!(node_type(n, 0) & NT_NESTED)) set_node_val(n, 1, node_next(n));
    else set_node_val(n, 0, node_next(n));
    set_node_prev(node_next(n), 0);
    set_node_next(n, 0);
    game->pending = 0;
}

static int store_phrase(int16_t type)          /* f_1b874: store the phrase as operand A or B */
{
    addr n = game->node;
    if ((node_type(n, 0) & NT_SLOT) == 0) { set_node_val(n, 0, game->phrase); set_node_type(n, 0, type); return 1; }
    if ((node_type(n, 1) & NT_SLOT) == 0 && (node_type(n, 0) & NT_SLOT) != type) {
        set_node_val(n, 1, game->phrase); set_node_type(n, 1, type); return 1;
    }
    heap_free(game->phrase);
    return 0;
}

static void phrase_add_word(void)                 /* f_1b9a4: add the token's word to the phrase */
{
    addr t = game->tok_p;
    game->phrase = heap_realloc(game->phrase, game->phrase_len + 2);
    int16_t k = game->phrase_len;
    ww(game->phrase + k, tok_word(t) + 0x8000);   /* a word reference: top bit set */
    game->phrase_len = k + 2;
    game->tok_p = t + 3;
}

static int phrase_noun(void)                  /* f_1b9fc: noun or adjective */
{
    uint8_t c = tok_class(game->tok_p);
    if (c != 4 && c != 6) return 0;
    game->noun_seen = 1;
    phrase_add_word();
    return 1;
}

static int phrase_qualifier(void)                  /* f_1ba32: "from", "containing", "out of" */
{
    if (!game->noun_seen) return 0;
    addr t = game->tok_p;
    uint16_t w = tok_word(t);
    if (w == game->w_from || w == game->w_containing || (w == game->w_out && tok_word(t + 3) == game->w_of)) {
        phrase_add_word();
        if (w == game->w_out) phrase_add_word();
        if (tok_class(game->tok_p) == TC_ARTICLE) game->tok_p += 3;
        return 1;
    }
    return 0;
}

static int phrase_exceptions(void)                  /* f_1bad4: "but X and Y" */
{
    if (tok_class(game->tok_p) != TC_BUT) return 0;
    phrase_add_word();
    while (tok_class(game->tok_p) == TC_ARTICLE) {
        game->tok_p += 3;
        do { while (phrase_noun()) ; } while (phrase_qualifier());
        if (tok_class(game->tok_p) != TC_AND) return 1;
        phrase_add_word();
    }
    return 0;
}

static int parse_phrase(void)                  /* f_1b8f2: collect a noun phrase */
{
    int16_t n;
    game->phrase_len = 2;
    game->phrase = heap_realloc(0, 2);
    if (tok_class(game->tok_p) == TC_ARTICLE) { game->noun_seen = 1; game->tok_p += 3; }
    for (;;) {
        while (phrase_noun()) ;
        if (phrase_qualifier()) continue;
        int more = phrase_exceptions();
        n = game->phrase_len;
        if (!more) break;
    }
    if (game->phrase_len < 3) {
        heap_free(game->phrase);
        game->phrase = 0;
    } else {
        int16_t k = game->phrase_len;
        game->phrase = heap_realloc(game->phrase, k + 1);
        wb(game->phrase + k, 0x1F);
        game->phrase_len = k + 1;
        set_str_len(game->phrase, k + 1);
    }
    return n > 2;
}

/* match the tokens against the current verb's text */
static int match_verb(void)  /* f_1b5f8 */
{
    for (;;) {
        addr start = game->tok_p, p;
        for (p = game->verb + 2; tok_class(game->tok_p) != TC_STOP && p; p = text_skip(p, 0)) {
            addr node = game->node;
            uint16_t c = rb(p);
            if (tok_class(game->tok_p) == TC_AND) {     /* "and": another command with the same verb */
                node_new();
                set_node_next(node, game->node);
                set_node_prev(game->node, node);
                p = game->verb + 2;
                set_node_head(game->node, game->verb_no << 7);
                game->tok_p += 3;
            }
            if (rb(p) <= 0x5F) {
                if (c == 1 || c == 2) {
                    game->noun_seen = 0;
                    if (c == 1 && tok_class(game->tok_p) == TC_ALL) {      /* "all" */
                        c = 0x21;
                        game->tok_p += 3;
                        game->noun_seen = 1;
                    }
                    if ((parse_phrase() || (c & 0x20)) && !store_phrase(c)) { text_stack_free(); return 0; }
                } else if (rb(p) == '"' && tok_class(game->tok_p) == TC_QUOTE) {
                    game->pending = game->node;
                    game->pend_tok = game->tokens;
                    game->phrase = 0;
                    if (!store_phrase(rb(p + 1) + 0x80)) { text_stack_free(); return 0; }
                    return 1;
                } else if (rb(p) == '"' && SHADOWS)
                    p++;                  /* (its argument) */
            } else if (token_matches(game->tok_p, p))
                game->tok_p += 3;
        }
        if (tok_class(game->tok_p) == TC_STOP || game->tok_p == start) {
            text_stack_free();
            return tok_class(game->tok_p) == TC_STOP;
        }
    }
}

static int parse_command(void)                  /* f_1b52e: parse one command */
{
    int ok = 0;
    game->verb_no = 0;
    for (;;) {
        game->tok_p = game->tokens;
        if (game->pending == 0 || tok_class(game->tokens) != TC_QUOTE) {
            node_new();
            game->nodes = game->node;
            set_node_head(game->node, game->verb_no << 7);
        } else {
            game->nodes = 0;
            game->node = game->pending;
            attach_quoted();
            game->tokens = game->pend_tok;
            game->verb_no = node_head(game->node) >> 7;
            game->tok_p += 3;
        }
        game->verb = game->verbs + rw(game->verb_index + game->verb_no * 2);
        if (match_verb()) { game->tokens = game->tok_p + 3; ok = 1; break; }
        nodes_free(game->nodes);
        game->verb_no++;
        if (game->verb_no >= game->n_verbs) break;
    }
    if (game->verb_no == game->n_verbs) game->pending = 0;
    return ok;
}

/* share operands between "X and Y" commands ("take the sword and the rope") */
static void share_operands(void)  /* f_1c13c */
{
    addr head = game->tree;
    while (head) {
        addr p = head, q, end;
        while (node_next(p) && node_head(node_next(p)) >> 7 == node_head(head) >> 7) p = node_next(p);
        end = node_next(p);
        q = p;
        while (p = q, p != head) {
            q = node_prev(p);
            if ((node_type(q, 1) & NT_SLOT) == 0) {
                if ((node_type(q, 0) & NT_SLOT) == NT_A) {
                    if ((node_type(p, 0) & NT_SLOT) == NT_A) {
                        if ((node_type(p, 1) & NT_SLOT) == NT_B) {
                            set_node_type(q, 1, node_type(p, 1) | NT_SHARED);
                            set_node_val(q, 1, node_val(p, 1));
                        }
                    } else if ((node_type(p, 1) & NT_SLOT) == 0) {
                        set_node_type(q, 1, node_type(p, 0));
                        set_node_val(q, 1, node_val(p, 0));
                        set_node_next(q, node_next(p));
                        if (node_next(q)) set_node_prev(node_next(q), q);
                        set_node_type(p, 0, 0);
                        set_node_val(p, 0, 0);
                        set_node_next(p, 0);
                        nodes_free(p);
                    }
                } else if ((node_type(p, 0) & NT_SLOT) == NT_A) {
                    if ((node_type(p, 1) & NT_SLOT) == 0) set_node_type(p, 0, (node_type(p, 0) & ~NT_SLOT) | NT_B);
                } else if ((node_type(p, 1) & NT_SLOT) == NT_A) {
                    set_node_type(q, 1, node_type(p, 1) | NT_SHARED);
                    set_node_val(q, 1, node_val(p, 1));
                }
            }
        }
        for (;;) {
            p = q;
            q = node_next(p);
            head = end;
            if (q == end) break;
            if ((node_type(p, 1) & NT_SLOT) != 0 && (node_type(q, 1) & NT_SLOT) == 0) {
                if ((node_type(q, 0) & NT_SLOT) == NT_A && (node_type(p, 0) & NT_SLOT) == NT_A)
                    set_node_type(q, 0, (node_type(q, 0) & ~NT_SLOT) | NT_B);
                if ((node_type(p, 1) & NT_SLOT) == (node_type(q, 0) & NT_SLOT)) {
                    set_node_type(q, 1, node_type(q, 0));
                    set_node_val(q, 1, node_val(q, 0));
                    set_node_type(q, 0, node_type(p, 0) | NT_SHARED);
                    set_node_val(q, 0, node_val(p, 0));
                }
            }
        }
    }
}

void parse(void)  /* jt_79 */
{
    addr opa = game->opa, last = 0;
    game->tokens = off2ptr(op_word(opa)) + 2;
    game->tree = 0;
    while (tok_class(game->tokens) != TC_END) {
        if (!parse_command()) {
            nodes_free(game->tree);
            heap_free(off2ptr(op_word(opa)));
            set_op_byte(opa, 0);
            return;
        }
        if (!game->tree) game->tree = game->nodes;
        else {
            for (last = game->tree; node_next(last); last = node_next(last)) ;
            set_node_next(last, game->nodes);
        }
        if (game->nodes) set_node_prev(game->nodes, last);
    }
    share_operands();
    set_op_byte(opa, 1);
    set_op_word(game->opb, ptr2off(game->tree));
    heap_free(off2ptr(op_word(opa)));
}

/* ---- compiler ---- */

static void emit(uint8_t b) { game->code_out = str_append(game->code_out, b); }

static void compile_operand(addr n, int16_t k)  /* f_1c500 */
{
    uint16_t t = node_type(n, 0);
    addr s;
    if ((t & 0x1F) == k) s = node_val(n, 0);
    else { t = node_type(n, 1); s = (t & 0x1F) == k ? node_val(n, 1) : 0; }
    if (!s) { emit(0xFF); return; }
    emit(0xFD);
    if (!(t & 0x80)) {
        for (uint16_t i = 0; i < rb(s + 1); i++) emit(rb(s + i));
    } else {
        uint8_t l = rb(game->code_out + 1);
        emit(0);
        emit(0);
        compile(s);
        wb(game->code_out + l + 1, rb(game->code_out + 1) - l);
    }
}

static void compile_node(addr n)  /* f_1c62c */
{
    if ((node_type(n, 0) & NT_ALL) || (node_type(n, 1) & NT_ALL)) emit(0xEC);   /* "all": loop */
    emit(node_head(n) >> 8);
    emit(node_head(n) & 0xFF);
    compile_operand(n, 1);
    compile_operand(n, 2);
}

void compile(addr n)  /* jt_7A */
{
    do { compile_node(n); n = node_next(n); } while (n);
    emit(0xE1);
}
