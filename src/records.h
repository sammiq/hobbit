/* Mac Hobbit 1.1 port: named access to the game's data records.
 *
 * The records stay as the big-endian bytes the game loads and saves (in M[]);
 * these accessors only name their fields. Getters are the field name, setters
 * are set_<field>. Offsets are bytes from the start of the record.
 */
#ifndef RECORDS_H
#define RECORDS_H
#include "mem.h"
#include "game.h"

/* ---- context: 32 bytes on the database heap, one per running routine ----
 *  +0  parent context (offset)     +2  pc (offset)    +4  current instruction
 *  +6  flag (the last test)        +7  kind (1 fail, 2 react, 3 turn, 4 pre-check,
 *                                       5 post, 6 main)
 *  +8  operand A   +C operand B    +10/+14/+18 registers r1-r3 (4 bytes each)
 *  +1C order's code (offset)       +1E ordering actor (FF: none)   +1F "all" loop index */
enum { CTX_SIZE = 0x20 };
static inline uint16_t ctx_parent(addr c)     { return rw(c); }
static inline void set_ctx_parent(addr c, uint16_t v) { ww(c, v); }
static inline uint16_t ctx_pc(addr c)         { return rw(c + 2); }
static inline void set_ctx_pc(addr c, uint16_t v) { ww(c + 2, v); }
static inline uint16_t ctx_insn(addr c)       { return rw(c + 4); }
static inline void set_ctx_insn(addr c, uint16_t v) { ww(c + 4, v); }
static inline uint8_t ctx_flag(addr c)        { return rb(c + 6); }
static inline void set_ctx_flag(addr c, uint8_t v) { wb(c + 6, v); }
static inline uint8_t ctx_kind(addr c)        { return rb(c + 7); }
static inline void set_ctx_kind(addr c, uint8_t v) { wb(c + 7, v); }
static inline addr ctx_opa(addr c)            { return c + 8; }
static inline addr ctx_opb(addr c)            { return c + 0xC; }
static inline addr ctx_reg(addr c, int n)     { return c + 0x10 + 4 * (n - 1); }   /* r1-r3 */
static inline uint16_t ctx_order_code(addr c) { return rw(c + 0x1C); }
static inline void set_ctx_order_code(addr c, uint16_t v) { ww(c + 0x1C, v); }
static inline uint8_t ctx_orderer(addr c)     { return rb(c + 0x1E); }
static inline void set_ctx_orderer(addr c, uint8_t v) { wb(c + 0x1E, v); }
static inline uint8_t ctx_loop(addr c)        { return rb(c + 0x1F); }
static inline void set_ctx_loop(addr c, uint8_t v) { wb(c + 0x1F, v); }

/* ---- operand (and register): 4 bytes: byte value (FF: none/any), pad, word ---- */
static inline uint8_t op_byte(addr o)         { return rb(o); }
static inline void set_op_byte(addr o, uint8_t v) { wb(o, v); }
static inline uint16_t op_word(addr o)        { return rw(o + 2); }
static inline void set_op_word(addr o, uint16_t v) { ww(o + 2, v); }
static inline void copy_operand(addr to, addr from) { wl(to, rl(from)); }

/* ---- object (block 4) ----
 *  +0 location (a room if flags & 0x80, else the containing object)
 *  +1 flags: 0x80 in a room, 0x40 alias, 0x20 see-through, 0x1F relation to the holder
 *  +2 first object inside   +3 next object in the same place
 *  +4 status: 1 animate, 2 dead, 4 open, 8 light, 0x10 present, 0x80 needs light
 *  +5 alias: the object it stands for   +11 count of (action, handler) pairs */
enum {                    /* object flags (+1) */
    OF_IN_ROOM = 0x80, OF_ALIAS = 0x40, OF_SEE_THROUGH = 0x20,
    OF_RELATION = 0x1F     /* how it is held: message 1 "being carried by", 2 "in", 3 "on", 4 "under" */
};
enum {                    /* object status (+4) */
    ST_ANIMATE = 1, ST_DEAD = 2, ST_OPEN = 4, ST_LIGHT = 8, ST_PRESENT = 0x10, ST_NEEDS_LIGHT = 0x80
};
#define OBJ(n)  (game->objs + rw(game->obj_index + (uint8_t)(n) * 2))
static inline uint8_t obj_location(int o)     { return rb(OBJ(o)); }
static inline void set_obj_location(int o, uint8_t v) { wb(OBJ(o), v); }
static inline uint8_t obj_flags(int o)        { return rb(OBJ(o) + 1); }
static inline void set_obj_flags(int o, uint8_t v) { wb(OBJ(o) + 1, v); }
static inline uint8_t obj_first(int o)        { return rb(OBJ(o) + 2); }
static inline void set_obj_first(int o, uint8_t v) { wb(OBJ(o) + 2, v); }
static inline uint8_t obj_next(int o)         { return rb(OBJ(o) + 3); }
static inline void set_obj_next(int o, uint8_t v) { wb(OBJ(o) + 3, v); }
static inline uint8_t obj_status(int o)       { return rb(OBJ(o) + 4); }
static inline void set_obj_status(int o, uint8_t v) { wb(OBJ(o) + 4, v); }
static inline uint8_t obj_alias(int o)        { return rb(OBJ(o) + 5); }

/* ---- room (block 3) ----
 *  +0 flags: 0x80 visited, 0x60 lit, 0x1F exit count   +1 first object (FF: none)
 *  +2 exits, 3 bytes each: direction 1-10, room, door object (FF: none); then the text */
enum { RF_VISITED = 0x80, RF_LIT = 0x60, RF_EXITS = 0x1F };   /* room flags (+0) */
#define ROOM(n) (game->rooms + rw(game->room_index + (uint8_t)(n) * 2))
static inline uint8_t room_flags(int r)       { return rb(ROOM(r)); }
static inline void set_room_flags(int r, uint8_t v) { wb(ROOM(r), v); }
static inline uint8_t room_first(int r)       { return rb(ROOM(r) + 1); }
static inline void set_room_first(int r, uint8_t v) { wb(ROOM(r) + 1, v); }
static inline int room_exit_count(int r)     { return room_flags(r) & RF_EXITS; }
static inline addr room_exit(int r, int i)    { return ROOM(r) + 2 + 3 * i; }
static inline uint8_t exit_dir(addr e)        { return rb(e); }
static inline uint8_t exit_room(addr e)       { return rb(e + 1); }
static inline uint8_t exit_door(addr e)       { return rb(e + 2); }

/* ---- verb record (block 2): flag bytes, then the verb's text ----
 * flags0: 0x40 don't report it, 0x20 needs light
 * flags1: 0x80 no operand A, 0x40 no reach check, 0x20/0x10 A must be animate/a thing,
 *         0x08 no operand B, 0x02/0x01 B must be animate/a thing */
enum { VF0_SILENT = 0x40, VF0_NEEDS_LIGHT = 0x20 };
enum { VF1_NO_A = 0x80, VF1_NO_REACH = 0x40, VF1_A_ANIMATE = 0x20, VF1_A_THING = 0x10,
       VF1_NO_B = 0x08, VF1_B_ANIMATE = 0x02, VF1_B_THING = 0x01 };
static inline uint8_t verb_flags0(addr v)     { return rb(v); }
static inline uint8_t verb_flags1(addr v)     { return rb(v + 1); }
static inline addr verb_text(addr v)          { return v + 2; }

/* ---- action handler record (block 1): flags, then (HF_PRE) the distance back to
 *      the pre-check routine; (HF_POST) the post routine follows the record.
 *      For non-verb actions HF_A/HF_B say how operands A/B are matched. ---- */
enum { HF_POST = 1, HF_PRE = 2, HF_B = 0x0C, HF_A = 0x30, HF_ENDS_TURN = 0x40 };
static inline addr action_handler(int n)      { return rl(game->action_table + 4 * n); }
static inline uint8_t handler_flags(addr h)   { return rb(h); }
static inline uint8_t handler_pre_dist(addr h) { return rb(h + 1); }

/* ---- instruction: 2 bytes: opcode = b0*2 + (b1>>7); b1: 0x40 = skip the
 *      objects' own handlers, operand modes in bits 3-5 (A) and 0-2 (B) ---- */
static inline uint8_t insn_modes(addr i)      { return rb(i + 1); }
static inline int ctx_insn_skips_objects(addr c) { return insn_modes(off2ptr(ctx_insn(c))) & 0x40; }

/* ---- the database's variables (game->var[], byte values) ---- */
static inline uint8_t var_byte(int v)         { return rb(game->var[v]); }
static inline void set_var_byte(int v, uint8_t x) { wb(game->var[v], x); }

/* ---- dynamic string: 2-byte length (counting itself), then the bytes ---- */
static inline uint16_t str_len(addr s)        { return rw(s); }
static inline void set_str_len(addr s, uint16_t v) { ww(s, v); }

/* ---- parse node: 20 bytes on the heap (parser.c) ----
 *  +0 action << 7   +2/+3 operand types (1 A, 2 B; 0x80 nested node, 0x40 shared,
 *  0x20 "all")      +4/+8 phrase or nested node (pointers)   +C next   +10 previous */
enum { NODE_SIZE = 0x14 };
enum { NT_A = 1, NT_B = 2, NT_SLOT = 0x1F, NT_ALL = 0x20, NT_SHARED = 0x40, NT_NESTED = 0x80 };
static inline int16_t node_head(addr n)       { return sw(n); }
static inline void set_node_head(addr n, uint16_t v) { ww(n, v); }
static inline uint8_t node_type(addr n, int k) { return rb(n + 2 + k); }        /* k 0: A, 1: B */
static inline void set_node_type(addr n, int k, uint8_t v) { wb(n + 2 + k, v); }
static inline addr node_val(addr n, int k)    { return rl(n + 4 + 4 * k); }
static inline void set_node_val(addr n, int k, addr v) { wl(n + 4 + 4 * k, v); }
static inline addr node_next(addr n)          { return rl(n + 12); }
static inline void set_node_next(addr n, addr v) { wl(n + 12, v); }
static inline addr node_prev(addr n)          { return rl(n + 16); }
static inline void set_node_prev(addr n, addr v) { wl(n + 16, v); }

/* ---- token: 3 bytes: word class (0 end, 10 "and", 11 full stop, 17 quote),
 *      then the word's dictionary offset ---- */
enum { TC_END = 0, TC_NOUN = 4, TC_ADJECTIVE = 6, TC_ARTICLE = 8, TC_AND = 10, TC_STOP = 11,
       TC_ALL = 12, TC_BUT = 13, TC_QUOTE = 17 };
static inline uint8_t tok_class(addr t)       { return rb(t); }
static inline uint16_t tok_word(addr t)       { return rw(t + 1); }
#endif
