/* Mac Hobbit 1.1 port: the program's global state, and the games it runs.
 *
 * The Mac program keeps these in its A5 globals; each field's comment gives the
 * original address in The Hobbit (DAT_000xxxxx in the Mac program). Fields that
 * start with a value other than zero get it from CODE 256 at start-up
 * (game_init), so nothing is hard-coded. Pointers (addr) point into M[]: the
 * database, its heap, or the constants in CODE 1.
 *
 * The Fellowship of the Ring (parts 1 and 2) is the same program with its
 * globals in other places and C64-style pictures; The Shadows of Mordor is a
 * later version of it (ENGINE_SHADOWS, see game.c), and The Crack of Doom a later
 * one still (ENGINE_CRACK): struct profile.
 */
#ifndef GAME_H
#define GAME_H
#include <stdint.h>
#include "mem.h"

/* the database's variables (pointers to them at DAT_000151bc..e0). The Hobbit
 * and Fellowship have the first ten, in this order; Shadows has nine (db_load). */
enum {
    V_END_SIGNATURE,          /* written at the head of an ending file (Fellowship part 1) */
    V_FIRST_THING,
    V_SIGNATURE,              /* at the head of a saved game */
    V_START_SIGNATURE,        /* an ending file this game can start from (part 2) */
    V_PLAYER, V_RESTORE, V_SAVE, V_LIGHTS,
    V_SHOW_ALL, V_SUBJECT,
    V_RESTORED,               /* Shadows only: cleared after a restore */
    N_VARS
};

/* built-in messages in CODE 1 (DAT_00015180..ac) */
enum {
    MSG_UNKNOWN_WORD, MSG_ANY_OF, MSG_DONT_BE_SILLY, MSG_STOPS, MSG_FUNNY_LOOK,
    MSG_CANT_SEE_ANY, MSG_CANT_SEE_ANYTHING, MSG_UNFORTUNATELY_CANT, MSG_CANT,
    MSG_TRY_TO, MSG_TRIES_TO, MSG_TOO_DARK, N_MSGS
};

/* an actor (the 12-byte entries at DAT_000156d0; offsets into block 1 or FFFF) */
struct actor {
    uint8_t obj;
    uint8_t pad;
    uint16_t ctx;             /* top context (offset) */
    int16_t react;            /* run when another actor acts in view */
    int16_t turn;             /* run at the start of each turn */
    int16_t fail;             /* run when an ordered action fails */
    int16_t main;             /* the actor's main routine */
};
#define MAX_ACTORS 32         /* The Hobbit has 20, Fellowship 26 and 31 */

struct game {
    /* run state */
    uint8_t quit;             /* 15138: FF start, 1 quit, 2 restart, 3 game over */
    uint32_t rng;             /* 1513a */

    /* the database (FUN_00010824) */
    addr db;                  /* 15148 */
    int16_t db_top;           /* 15146 */
    int16_t db_errors;        /* 15144 */
    addr letters;             /* 1514c: dictionary letter index */
    addr suffixes;            /* 15150 */
    addr abbrevs;             /* 15154 */
    addr base;                /* 15158: offsets are relative to this */
    addr code;                /* 1515c: block 1 */
    addr verbs, verb_index;   /* 15160, 15164: block 2 */
    addr rooms, room_index;   /* 15168, 1516c: block 3 */
    addr objs, obj_index;     /* 15170, 15174: block 4 */
    addr heap;                /* 15178: 3000-byte heap */
    addr action_table;        /* 1517c */
    addr msg[N_MSGS];         /* 15180 */
    int16_t n_verbs;          /* 151b0 */
    uint8_t n_objs;           /* 151b2 */
    int16_t obj_len;          /* 151b4 */
    int16_t room_len;         /* 151b6 */
    int16_t n_actors;         /* 151b8 */
    int16_t code_len;         /* 151ba */
    addr var[N_VARS];         /* 151bc */
    int16_t heap_free;        /* 15928: free list */
    struct actor actors[MAX_ACTORS];   /* 156d0 */

    /* dictionary offsets of the words the program uses (FUN_00010c38) */
    int16_t w_and, w_but, w_containing, w_down, w_east, w_from, w_north, w_northeast,
            w_northwest, w_of, w_out, w_someone, w_south, w_southeast, w_southwest,
            w_the, w_to, w_up, w_west, w_you, w_your;   /* 151e4..1520c */

    /* the interpreter */
    struct actor *cur_actor;  /* 15936 */
    int16_t actor_idx;        /* 1593c */
    uint8_t actor;            /* 156ce: the current actor's object */
    addr ctx;                 /* 15932: current context */
    addr pc;                  /* 1593e */
    int16_t op;               /* 156c4: opcode / action */
    addr opa, opb;            /* 156c6, 156ca: -> the context's operands */
    uint8_t arg;              /* 1593a: operand FB */
    addr handler;             /* 1592e: action handler record */
    addr verb;                /* 1520e: current verb record */
    int16_t skip_rest;        /* 1523a */
    int16_t reacting;         /* 1523c */
    int16_t stop;             /* 1523e */
    int16_t n_matched;        /* 15240 */
    uint8_t err_obj;          /* 15242 */
    int16_t err;              /* 15244: 0 ok, 2 message, 3 failed, 4, 5 */
    addr err_msg;             /* 15246 */
    int16_t other_idx;        /* 15f2c */
    addr other_ctx;           /* 15f2e */

    /* Shadows only (their addresses there) */
    int16_t fail_saved;       /* 15238: fail_with saved registers 1 and 2's bytes */
    uint8_t fail_a, fail_b;   /* 15235, 15236 */
    int16_t verb_suffix;      /* 15510: print_verb adds the verbs' suffix ("goes") */
    int16_t to_menu;          /* 152c8: output goes to the Become menu (opcode 0x159) */

    /* Crack only (its addresses) */
    int16_t after_open;       /* 151f0: the last character opened a bracket or quote */
    uint8_t last_out;         /* 151f2: the last character (newline as space) */
    int16_t in_messages;      /* 15330 != 15328: output to the message window */

    /* text output */
    addr str_dst;             /* 1513e: string being built */
    int16_t to_str;           /* 15142 */
    int16_t col;              /* 1524a */
    int16_t cap;              /* 1524c: capitalise the next letter */
    int16_t brk;              /* 1524e: last break position, or -1 */
    addr xlat;                /* 15250: character translation */
    int16_t stop_at;          /* 15512 */
    int16_t printing;         /* 15514 */
    int16_t saved_printing;   /* 15516 */
    int16_t in_synonyms;      /* 15518 */
    addr text_stack;          /* 1551a */
    int16_t text_depth;       /* 1551e */
    addr text_p;              /* 15f5c */
    int16_t text_mode;        /* 15f60 */
    int16_t width;            /* 159cc */

    /* dictionary search */
    addr dict_entry;          /* 1592a */
    addr dict_p, dict_end;    /* 15f52, 15f56 */
    int16_t word_len;         /* 15f5a */

    /* object lists */
    uint8_t list_prev, list_cur;   /* 15520, 15521 */

    /* input and parsing */
    addr phrase;              /* 15522: noun phrase being built or matched */
    addr tok_p;               /* 15526 */
    addr pend_tok;            /* 1552a */
    addr node;                /* 1552e */
    addr nodes;               /* 15532 */
    addr pending;             /* 15536 */
    int16_t phrase_len;       /* 1553a */
    int16_t verb_no;          /* 1553c */
    int16_t noun_seen;        /* 1553e */
    int16_t prev_len;         /* 15540 */
    addr word_entry;          /* 15542 */
    addr code_out;            /* 15942 */
    int16_t last_ch;          /* 15f1e */
    int16_t quote;            /* 15f62 */
    int16_t in_pos;           /* 15f64 */
    int16_t tok_type;         /* 15f66 */
    addr input;               /* 15f68 */
    addr tokens;              /* 15fe8 */
    addr tree;                /* 15fec */

    /* constant tables from CODE 256 */
    uint8_t ctype[257];       /* 1555c: index c + 1 */
};

extern struct game *game;
void game_init(void);         /* initial values from CODE 256 (after mem_init) */

/* ---- the games ---- */

enum { PIC_SPECTRUM, PIC_C64, PIC_MAC };
enum { ENGINE_HOBBIT, ENGINE_SHADOWS, ENGINE_CRACK };   /* each later one builds on the last */

struct shift { addr from; int16_t by; };

struct profile {
    const char *id;           /* its folder under data/, and its save file's name */
    const char *title;
    long code1, code2;        /* the sizes of CODE 1 and 2, which tell the games apart */
    uint32_t globals;         /* bytes of A5 globals (CODE 0): CODE 256 goes at A5 minus this */
    const struct shift *shifts;   /* where The Hobbit's globals are in this game: from
                                     each address on, add `by` (ends with from = 0) */
    int pictures;             /* PIC_SPECTRUM, PIC_C64 or PIC_MAC (1-bit, The Crack of Doom) */
    addr dither;              /* the Mac's dither patterns for the pictures (this game's address) */
    int engine;               /* ENGINE_HOBBIT, ENGINE_SHADOWS or ENGINE_CRACK */
    int cells_w, cells_h;     /* PIC_SPECTRUM: the picture's size in 8x8 cells */
};
extern const struct profile *profile;
const struct profile *identify_game(const char *dir);   /* NULL if not one of them */
addr gaddr(addr hobbit);      /* The Hobbit's address of a global -> this game's */

#define PLAYER (rb(game->var[V_PLAYER]))   /* the player's object */
#define SHADOWS (profile->engine >= ENGINE_SHADOWS)   /* Shadows or Crack */
#define CRACK (profile->engine == ENGINE_CRACK)
#endif
