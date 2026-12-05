/* Mac Hobbit 1.1 port: actor contexts and the bytecode interpreter
 * (FUN_00010de2..FUN_00012a92 in the decompilation).
 *
 * A context (32 bytes on the database heap):
 *   +0 parent (offset)  +2 pc  +4 pc of the current instruction
 *   +6 flag  +7 kind (1 fail, 2 react, 3 turn, 4 pre-check, 5/6 post/main)
 *   +8 operand A  +C operand B  (4 bytes: byte value, pad, word)
 *   +10/+14/+18 registers r1-r3  +1C saved string  +1E ordering actor  +1F loop index
 * A context of kind 0 is an order waiting to be carried out (give_order).
 *
 * The Shadows of Mordor's version (SHADOWS) differs in a few places, marked. Its
 * actor 0 is object 0 ("You"), which asks for the player's commands, and
 * actor 1 runs last in every turn; the subject of an action by object 0 is the
 * player (subject()).
 */
#include <stdio.h>
#include "mem.h"
#include "hobbit.h"


addr verb_rec(void)
{
    addr v = game->verbs + rw(game->verb_index + game->op * 2);
    game->verb = v;
    return v;
}

/* print the current verb's text with subject a2; suffix (Shadows): add the
 * verbs' suffix, for a third-person report ("Frodo goes north") */
void print_verb(int16_t a1, int16_t a2, int16_t suffix)     /* f_10de2 */
{
    game->verb_suffix = suffix;
    set_var_byte(V_SUBJECT, a2);
    game->stop_at = a1;
    print_text_mode(verb_rec() + 2, 1);
    game->stop_at = 0;
    set_var_byte(V_SUBJECT, 0xFF);
    game->verb_suffix = 0;
}

uint16_t direction_word(int16_t n)                 /* jt_0A: direction word for exit n */
{
    int16_t i = (n & 0x7F) - 1;
    /* the table at DAT_00015212 points at these word globals */
    switch (i) {
    case 0: return game->w_north;     case 1: return game->w_south;
    case 2: return game->w_east;      case 3: return game->w_west;
    case 4: return game->w_northeast; case 5: return game->w_northwest;
    case 6: return game->w_southeast; case 7: return game->w_southwest;
    case 8: return game->w_up;        case 9: return game->w_down;
    }
    /* n = 0: the original reads through the long before the table (the verb pointer) */
    return i == -1 ? rw(game->verb) : 0;
}

int verb_silent(void) { return verb_flags0(verb_rec()) & VF0_SILENT; }  /* f_10e68 */
int verb_needs_light(void) { return verb_flags0(verb_rec()) & VF0_NEEDS_LIGHT; }  /* f_10e9c */
int verb_needs_reach(void) { return (verb_flags1(verb_rec()) & VF1_NO_REACH) == 0; }  /* f_10ed0 */
int verb_a_inanimate(void) { return verb_flags1(verb_rec()) & VF1_A_THING; }  /* f_10f10 */
int verb_a_animate(void) { return verb_flags1(verb_rec()) & VF1_A_ANIMATE; }  /* f_10f46 */
int verb_b_inanimate(void) { return verb_flags1(verb_rec()) & VF1_B_THING; }  /* f_10f7c */
int verb_b_animate(void) { return verb_flags1(verb_rec()) & VF1_B_ANIMATE; }  /* f_10fb2 */
int verb_no_a(void) { return verb_flags1(verb_rec()) & VF1_NO_A; }  /* f_10fe8 */
int verb_no_b(void) { return verb_flags1(verb_rec()) & VF1_NO_B; }  /* f_1101e */

/* handler record: flags; bit 1: byte 1 = distance back to the pre-check
 * routine; bit 0: the post routine follows the record */
addr handler_post(void)  /* f_11054 */
{
    addr h = game->handler;
    if (!(handler_flags(h) & HF_POST)) return 0;
    return (handler_flags(h) & HF_PRE) ? h + 2 : h + 1;
}

addr handler_pre(void)  /* f_1108e */
{
    addr h = game->handler;
    return (handler_flags(h) & HF_PRE) ? h - handler_pre_dist(h) : 0;
}

int action_ends_turn(void)  /* f_110be */
{
    addr h = game->handler;
    if (!h) return game->op < game->n_verbs;
    return (handler_flags(h) & HF_ENDS_TURN) != 0;
}

int16_t actor_index(int16_t obj)                /* jt_0B: actor index of an object */
{
    for (int16_t i = 0; i < game->n_actors; i++)
        if (game->actors[i].obj == (uint8_t)obj) return i;
    return -1;
}

addr ctx_new(void)  /* jt_0C */
{
    addr c = heap_realloc(0, 0x20);
    set_ctx_order_code(c, 0);
    set_ctx_orderer(c, 0xFF);
    set_ctx_kind(c, 0);
    set_ctx_flag(c, 1);
    set_ctx_loop(c, 0xFF);
    return c;
}

/* push a new context for the current actor */
addr ctx_push(addr code, int16_t kind)  /* f_11164 */
{
    addr c = ctx_new();
    struct actor *a = &game->actors[game->actor_idx];
    set_ctx_pc(c, ptr2off(code));
    set_ctx_kind(c, kind);
    set_ctx_parent(c, a->ctx);
    a->ctx = ptr2off(c);
    return c;
}

addr ctx_push_operands(addr code, int16_t kind)     /* f_111c2: ... with the current operands as r1, r2 */
{
    addr c = ctx_push(code, kind);
    copy_operand(ctx_reg(c, 1), game->opa);
    copy_operand(ctx_reg(c, 2), game->opb);
    return c;
}

void ctx_push_registers(addr code, int16_t kind)     /* f_11202: ... with the current registers */
{
    addr c = ctx_push(code, kind), x = game->ctx;
    copy_operand(ctx_reg(c, 1), ctx_reg(x, 1));
    copy_operand(ctx_reg(c, 2), ctx_reg(x, 2));
    copy_operand(ctx_reg(c, 3), ctx_reg(x, 3));
}

void ctx_free(addr c)                      /* f_11358: free a context */
{
    while (c) {                            /* Shadows frees its parents too */
        addr parent = SHADOWS ? off2ptr(ctx_parent(c)) : 0;
        if (ctx_orderer(c) != 0xFF) heap_free(off2ptr(ctx_order_code(c)));
        heap_free(c);
        c = parent;
    }
}

/* ---- Shadows' turn ---- */

static void run_one_actor(int16_t i)  /* Shadows' FUN_0001131c */
{
    struct actor *a = &game->actors[i];
    game->actor_idx = i;
    game->cur_actor = a;
    game->actor = a->obj;
    if (!is_dead(game->actor)) {
        update_visibility();
        if (a->turn != -1) ctx_push_registers(game->code + a->turn, 3);
        run_actor();
    } else {                               /* dead: drop its contexts */
        ctx_free(off2ptr(a->ctx));
        a->ctx = 0;
    }
}

/* has the actor of object obj an order waiting? */
static int order_waiting(uint8_t obj)  /* Shadows' FUN_00011230 */
{
    for (addr c = off2ptr(game->actors[actor_index(obj)].ctx); c; c = off2ptr(ctx_parent(c)))
        if (ctx_kind(c) == 0) return 1;
    return 0;
}

/* drop the player's waiting orders ("stop": opcode 0x15D) */
static void drop_orders(void)  /* Shadows' opcode 0x15D */
{
    struct actor *a = &game->actors[actor_index(PLAYER)];
    for (addr c = off2ptr(a->ctx); c; ) {
        uint16_t parent = ctx_parent(c);
        if (ctx_kind(c) == 0) {            /* free it and everything above it */
            set_ctx_parent(c, 0);
            ctx_free(off2ptr(a->ctx));
            a->ctx = parent;
        }
        c = off2ptr(parent);
    }
}

/* Actor 0 (object 0) reads a command unless the player has an order waiting;
 * then the player's actor, the others, and actor 1. Between actors the Mac
 * gives actor 0 another go if a key has been pressed (jt_3C); the port reads
 * whole lines, so that never happens. */
static void run_turn_shadows(void)  /* Shadows' FUN_00011282 */
{
    game->skip_rest = 0;
    if (!order_waiting(PLAYER)) {
        run_one_actor(0);
        if (game->skip_rest) return;
    }
    int16_t p = actor_index(PLAYER);
    if (p >= 0) run_one_actor(p);
    for (int16_t i = 2; i < game->n_actors && !is_dead(PLAYER); i++)
        if (i != p) run_one_actor(i);
    run_one_actor(1);
}

/* one turn: run every living actor */
void run_turn(void)  /* f_11262 */
{
    if (SHADOWS) { run_turn_shadows(); return; }
    for (game->actor_idx = 0; game->actor_idx < game->n_actors && !is_dead(PLAYER);
         game->actor_idx++) {
        struct actor *a = &game->actors[game->actor_idx];
        game->cur_actor = a;
        game->actor = a->obj;
        if (!is_dead(game->actor)) {
            if (game->actor != PLAYER || game->actor_idx == 0) {
                update_visibility();
                if (a->turn != -1) ctx_push_registers(game->code + a->turn, 3);
                run_actor();
                if (game->skip_rest) {
                    game->actor_idx = game->n_actors - 2;
                    game->skip_rest = 0;
                }
            }
        } else {                          /* dead: drop its contexts */
            while (a->ctx) {
                addr c = off2ptr(a->ctx);
                game->ctx = c;
                a->ctx = ctx_parent(c);
                ctx_free(c);
            }
        }
    }
}

void run_actor(void)  /* f_11392 */
{
    for (;;) {
        if (!interpret()) return;
        if (game->err == 0 && handler_post() && game->reacting == 0) {
            game->arg = game->actor;
            others_react();
            if (is_dead(game->actor)) return;
            if (is_dead(PLAYER)) return;
            uint8_t k = ctx_flag(game->ctx);
            game->err = (k == 4 || k == 5) ? k : 0;
        }
        if (game->err == 0) {
            game->stop = handler_post() == 0;
            if (SHADOWS && game->actor == 0) game->stop = 0;
            if (game->op < game->n_verbs && !(ctx_insn_skips_objects(game->ctx)))
                report_action();
            start_post_routine(5);
        } else
            report_failure();
    }
}

void do_action(void)                        /* f_11482: perform action game->op */
{
    game->err_obj = 0xFF;
    if (!try_operand_a() && game->err == 0) game->err = 3;
    set_ctx_flag(game->ctx, game->err == 0);
}

void start_post_routine(int16_t kind)                /* f_114be: start the post routine */
{
    if (handler_post()) game->ctx = ctx_push_operands(handler_post(), kind);
}

int run_pre_check(void)                         /* f_114e2: run the pre-check routine */
{
    if (!game->handler) { game->err = 3; return 0; }
    game->err = 0;
    if (!handler_pre()) return 1;
    game->ctx = ctx_push_operands(handler_pre(), 4);
    addr h = game->handler;
    uint16_t op = game->op;
    interpret();
    if (ctx_flag(game->ctx) == 0) { if (game->err == 0) game->err = 3; }
    else game->err = 0;
    game->op = op;
    game->handler = h;
    return game->err == 0;
}

/* ---- operands ---- */

static void store_register(int16_t sel, addr src)  /* f_12a36 */
{
    switch (sel & 3) {
    case 1: copy_operand(ctx_reg(game->ctx, 1), src); break;
    case 2: copy_operand(ctx_reg(game->ctx, 2), src); break;
    case 3: copy_operand(ctx_reg(game->ctx, 3), src); break;
    }
}

static int16_t decode_operand(int16_t mode, addr dst, int16_t off)  /* f_12a92 */
{
    addr p = game->pc + off;
    set_op_word(dst, 0);
    set_op_byte(dst, 0xFF);
    switch (mode & 7) {
    case 0:
        set_op_byte(dst, rb(p));
        off++;
        switch (op_byte(dst)) {
        case 0xFB: set_op_byte(dst, game->arg); break;
        case 0xFC: set_op_word(dst, rw(off2ptr(rw(p + 1)))); off += 2; break;
        case 0xFD: set_op_byte(dst, 0xFF); set_op_word(dst, ptr2off(p) + 1); off += rw(p + 1); break;
        case 0xFE: set_op_byte(dst, rb(off2ptr(rw(p + 1)))); off += 2; break;
        }
        break;
    case 1: set_op_word(dst, rw(p)); off += 2; break;
    case 2: copy_operand(dst, ctx_reg(game->ctx, 1)); break;
    case 3: copy_operand(dst, ctx_reg(game->ctx, 2)); break;
    case 4: copy_operand(dst, ctx_reg(game->ctx, 3)); break;
    case 5: set_op_byte(dst, SHADOWS ? subject() : game->actor); break;
    case 6: set_op_byte(dst, PLAYER); break;
    }
    return off;
}

uint16_t opcode_at(addr p) { return rb(p) * 2 + (rb(p + 1) >> 7); }  /* jt_0E */

/* Shadows' primitives are 0x159-0x1BF: most are The Hobbit's, renumbered; its
 * own are given 0x259-0x260 here. Actions are below 0x159. */
static uint16_t shadows_primitive(uint16_t op)
{
    if (op < 0x159) return op;                  /* an action */
    if (op <= 0x160) return op + 0x100;         /* new */
    if (op <= 0x164) return op - 6;             /* pictures and windows: 0x15B-0x15E */
    if (op <= 0x189) return op - 1;             /* 0x164-0x188 */
    return op;                                  /* 0x18A-0x1BF: the same */
}

/* ---- the interpreter (FUN_0001156a) ----
 * Runs the current actor's top context until it yields (returns 0) or an
 * action's post routine is to be run by the caller (returns 1). */

#define OPA   game->opa
#define OPB   game->opb
#define A     op_byte(OPA)
#define B     op_byte(OPB)
#define AW    op_word(OPA)
#define BW    op_word(OPB)
#define CTX   game->ctx
#define SETFLAG(x) set_ctx_flag(CTX, (x) ? 1 : 0)

int trace;

int interpret(void)  /* f_1156a */
{
    int16_t mode = 0;                     /* local_6: set by opcodes 0x160/0x161 */
top:
    if (game->cur_actor->ctx == 0)
        ctx_push(game->code + game->cur_actor->main, 6);
reload:
    game->ctx = off2ptr(game->cur_actor->ctx);
    game->opa = CTX + 8;
    game->opb = CTX + 12;
cont:
    if (is_dead(game->actor)) goto yield;
    game->pc = off2ptr(ctx_pc(CTX));
    mode = 0;
    for (;;) {
        addr pc = game->pc;
        uint8_t b = rb(pc);
        if (b >= 0xE0) {
            if (b >= 0xF0) {
                store_register(b >> 2, OPA);
                store_register(b, OPB);
                game->pc = pc + 1;
                continue;
            }
            if (b & 8) {
                switch (b & 7) {
                case 0: game->pc = off2ptr(rw(pc + 1)); break;
                case 1: game->pc = ctx_flag(CTX) == 1 ? off2ptr(rw(pc + 1)) : pc + 3; break;
                case 2: game->pc = ctx_flag(CTX) == 0 ? off2ptr(rw(pc + 1)) : pc + 3; break;
                case 4: set_ctx_loop(CTX, 0); game->pc = pc + 1; break;
                case 7: if (!game->stop) game->pc = pc + 1; goto yield;
                }
                continue;
            }
            /* E0-E7: return */
            int d6 = ctx_flag(CTX);
            if (((b == 0xE4 || b == 0xE5) && d6 == 0) || ((b == 0xE2 || b == 0xE3) && d6 == 1)) {
                game->pc = pc + 1;
                continue;
            }
            if ((b & 7) != 6) d6 = b & 1;
            addr old = CTX;
            uint32_t r1 = rl(ctx_reg(old, 1)), r2 = rl(ctx_reg(old, 2));
            game->cur_actor->ctx = ctx_parent(old);
            game->ctx = off2ptr(ctx_parent(old));
            uint8_t kind = ctx_kind(old);
            if (SHADOWS) set_ctx_parent(old, 0);   /* (its ctx_free frees parents too) */
            ctx_free(old);
            if (kind == 2 && game->reacting) { game->stop = 0; return 0; }
            if (!CTX) goto top;
            game->opa = CTX + 8;
            game->opb = CTX + 12;
            if (kind >= 4) {
                set_ctx_flag(CTX, kind == 4 ? d6 : 1);
                wl(OPA, r1);
                wl(OPB, r2);
                if (kind == 4) return 0;
                if (kind == 5) game->stop = SHADOWS ? game->actor != 0 : 1;
                goto cont;
            }
            if (kind == 1 && d6 == 0) {
                game->op = opcode_at(off2ptr(ctx_insn(CTX)));
                do_action();
                goto after_action;
            }
            goto cont;
        }
        if (game->stop) goto yield;
        set_ctx_insn(CTX, ptr2off(pc));
        game->op = opcode_at(pc);
        int16_t n = decode_operand(rb(pc + 1) >> 3, OPA, 2);
        n = decode_operand(rb(pc + 1), OPB, n);
        game->pc = pc + n;
        uint16_t op = SHADOWS ? shadows_primitive(game->op) : game->op;
        if (trace) fprintf(stderr, "[a%02x %04x op %03x A=%02x/%04x B=%02x/%04x]\n", game->actor,
                           ptr2off(pc), op, A, AW, B, BW);
        switch (op) {
        /* Shadows' own (its 0x159-0x160) */
        case 0x259: menu_output(B == 0); break;      /* output to the Become menu or not */
        case 0x25A:                                   /* report every verb, done and failed */
            for (game->op = 0; game->op < game->n_verbs; game->op++) {
                game->err = 0; report_action();
                game->err = 3; report_failure();
            }
            break;
        case 0x25B: game->op = B; print_verb(0, game->actor, 0); break;
        case 0x25D: drop_orders();             /* (no break in the original: on into 0x25C) */
            /* fall through */
        case 0x25C: set_op_word(OPA, ptr2off(game->objs + AW + rw(game->obj_index))); break;
        case 0x25E:                                   /* the verb of command node *A */
            game->verb = game->verbs + rw(game->verb_index + 2 * (sw(off2ptr(AW)) >> 7));
            SETFLAG(verb_flags0(game->verb) & 0x10);
            break;
        case 0x25F: wl(off2ptr(AW) + 0xC, 0); break;   /* the node's next */
        case 0x260: set_op_word(OPA, ptr2off(rl(off2ptr(AW) + 0xC))); break;

        case 0x15B: picture_close(); break;
        case 0x15C: picture_show(A, B); break;
        case 0x15D: use_main_window(); break;
        case 0x15E: use_message_window(); break;
        case 0x15F: game->xlat = off2ptr(AW); break;
        case 0x160: mode = 2; break;
        case 0x161: mode = 1; break;
        case 0x162: ui_save_ending(off2ptr(AW)); break;   /* Fellowship part 1 */
        case 0x163: ui_load_ending(off2ptr(AW)); break;   /* part 2 */
        case 0x164: fail_actor(); break;
        case 0x165: game->quit = A; break;
        case 0x166: game->skip_rest = 1; break;
        case 0x167: set_op_word(OPB, ptr2off(str_append(0, 0)));
            /* fall through */
        case 0x174: ww(off2ptr(AW), BW); break;
        case 0x168:
            set_op_byte(OPB, str_index(off2ptr(AW), B));
            SETFLAG(B != 0xFF);
            break;
        case 0x169: set_op_word(OPA, B + B + AW + 2); set_op_word(OPB, rw(off2ptr(AW))); break;
        case 0x16A: set_op_word(OPA, B + AW + 2); set_op_byte(OPB, rb(off2ptr(AW))); break;
        case 0x16B: heap_free(off2ptr(AW)); break;
        case 0x16C: str_drop_last(off2ptr(AW)); break;
        case 0x16D: str_remove(off2ptr(AW), B); break;
        case 0x16E: {
            addr s = str_append(off2ptr(AW), B);
            set_op_word(OPA, ptr2off(s));
            set_op_word(OPB, str_len(s) + AW - 1);
            break;
        }
        case 0x16F: set_op_word(OPA, ptr2off(str_append_terminated(off2ptr(AW), B))); break;
        case 0x170: set_op_word(OPA, rw(off2ptr(AW))); break;
        case 0x171: set_op_byte(OPA, rb(off2ptr(AW))); break;
        case 0x172: set_op_byte(OPA, rb(off2ptr(AW) + B)); break;
        case 0x173: break;
        case 0x175: wb(off2ptr(AW), B); break;
        case 0x176: fail_with(off2ptr(AW), B); break;
        case 0x177:
            give_order();
            set_ctx_pc(CTX, ptr2off(game->pc));
            goto reload;
        case 0x178:
            game->code_out = 0;
            compile(off2ptr(AW));
            set_op_word(OPB, ptr2off(game->code_out));
            nodes_free(off2ptr(AW));
            break;
        case 0x179: parse(); break;
        case 0x17A: tokenize(); break;
        case 0x17B: SETFLAG(read_command()); break;
        case 0x17C: print_word(direction_word(A)); break;
        case 0x17D: case 0x17E:
            game->str_dst = off2ptr(BW);
            game->to_str = 1;
            print_text_mode(room_text(A), op == 0x17D ? 2 : 1);
            set_op_word(OPA, ptr2off(game->str_dst));
            game->to_str = 0;
            break;
        case 0x17F: if (A == 0xFF) update_visibility(); else printer_switch(A); break;
        case 0x180: print_message_n(); break;
        case 0x181: if (A != 0xFF) print_name(B & 0xF, A, (B & 0xC0) + 2); break;
        case 0x182:
            game->str_dst = off2ptr(BW);
            game->to_str = 1;
            print_name(0, A, 1);
            set_op_word(OPA, ptr2off(game->str_dst));
            game->to_str = 0;
            break;
        case 0x183: print_number(A, B); break;
        case 0x185:                           /* Crack first works out who sees it */
            if (CRACK) update_visibility();
            goto print_message;
        case 0x184: game->printing = can_reach(PLAYER, B);
        print_message:
            set_op_byte(OPA, op_byte(ctx_reg(CTX, 1)));
            set_op_byte(OPB, op_byte(ctx_reg(CTX, 2)));
            print_text(off2ptr(AW));
            update_visibility();
            break;
        case 0x186: print_word(AW); break;
        case 0x187: print_char(A); break;
        case 0x188: wait_key(); break;
        case 0x189:
            player_changed(B);
            if (game->actor == PLAYER) game->actor = B;
            game->actors[0].obj = B;
            set_var_byte(V_PLAYER, B);
            break;
        case 0x18A: SETFLAG(actor_doing_with_b()); break;
        case 0x18B: SETFLAG(actor_doing_with_a()); break;
        case 0x18C: SETFLAG(actor_doing_action()); break;
        case 0x18D: clear_status_bits(A, ST_OPEN); break;
        case 0x18E: set_status_bits(A, ST_OPEN); break;
        case 0x18F: clear_status_bits(A, ST_DEAD); break;
        case 0x190: set_status_bits(A, ST_DEAD); break;
        case 0x191: clear_status_bits(A, ST_LIGHT); break;
        case 0x192: set_status_bits(A, ST_LIGHT); break;
        case 0x193: clear_status_bits(A, ST_PRESENT); break;
        case 0x194: set_status_bits(A, ST_PRESENT); break;
        case 0x195: SETFLAG(is_inside(B, A)); break;
        case 0x196: SETFLAG(are_near(A, B)); break;
        case 0x197: SETFLAG(can_reach(A, B)); break;
        case 0x198: SETFLAG(status_bits(A, ST_LIGHT) && status_bits(A, ST_NEEDS_LIGHT)); break;
        case 0x199: SETFLAG(status_bits(A, ST_LIGHT)); break;
        case 0x19A: SETFLAG(status_bits(A, 0x20)); break;
        case 0x19B: SETFLAG(can_see(A)); break;
        case 0x19C:
            if (is_alias(A)) { set_op_byte(OPA, alias_target(A)); set_ctx_flag(CTX, 1); }
            else set_ctx_flag(CTX, 0);
            break;
        case 0x19D: SETFLAG(is_animate(A)); break;
        case 0x19E: SETFLAG(is_present(A)); break;
        case 0x19F: SETFLAG(is_dead(A)); break;
        case 0x1A0: SETFLAG(is_open(A)); break;
        case 0x1A1: set_room_flags(A, room_flags(A) & ~RF_VISITED); break;
        case 0x1A2: set_room_flags(A, room_flags(A) | RF_VISITED); break;
        case 0x1A3: SETFLAG(room_flags(A) & RF_VISITED); break;
        case 0x1A4: if (A != 0xFF) set_op_byte(OPA, room_first(A)); break;
        case 0x1A5: if (A != 0xFF) set_op_byte(OPA, obj_first(A)); break;
        case 0x1A6: if (A != 0xFF) set_op_byte(OPA, obj_next(A)); break;
        case 0x1A7: move_to_room(A, B); break;
        case 0x1A8: move_into_object(A, B); break;
        case 0x1A9: set_op_byte(OPA, container_of(A)); break;
        case 0x1AA: set_op_byte(OPA, room_of(A)); break;
        case 0x1AB: set_op_word(OPA, ptr2off(ROOM(A))); break;
        case 0x1AC: set_op_word(OPA, ptr2off(OBJ(A))); break;
        case 0x1AD: SETFLAG(AW == BW); break;
        case 0x1AE: SETFLAG(A == B); break;
        case 0x1AF: SETFLAG(B < A); break;
        case 0x1B0: SETFLAG(A < B); break;
        case 0x1B1: SETFLAG(random_below(100) < A); break;
        case 0x1B2: set_op_byte(OPA, random_below(A)); break;
        case 0x1B3: set_op_byte(OPA, A | B); break;
        case 0x1B4: set_op_byte(OPA, A ^ B); break;
        case 0x1B5: { uint8_t r = A & B; set_op_byte(OPA, r); SETFLAG(r); break; }
        case 0x1B6: set_op_byte(OPA, A >> (B & 0x3F)); break;
        case 0x1B7: set_op_byte(OPA, A << (B & 0x3F)); break;
        /* the memory arithmetic: Crack also returns the result (in B for
           decrement and increment; in A, with the borrow or carry in B, else) */
        case 0x1B8: wb(off2ptr(AW), rb(off2ptr(AW)) - 1); if (CRACK) set_op_byte(OPB, rb(off2ptr(AW))); break;
        case 0x1B9: {
            uint16_t r = rb(off2ptr(AW)) - B;
            wb(off2ptr(AW), r);
            if (CRACK) { set_op_byte(OPA, r); set_op_byte(OPB, r >> 8); }
            break;
        }
        case 0x1BA: set_op_word(OPA, AW - B); break;
        case 0x1BB: { uint16_t r = A - B; set_op_byte(OPA, r); set_op_byte(OPB, r >> 8); break; }
        case 0x1BC: wb(off2ptr(AW), rb(off2ptr(AW)) + 1); if (CRACK) set_op_byte(OPB, rb(off2ptr(AW))); break;
        case 0x1BD: {
            uint16_t r = rb(off2ptr(AW)) + B;
            wb(off2ptr(AW), r);
            if (CRACK) { set_op_byte(OPA, r); set_op_byte(OPB, r >> 8); }
            break;
        }
        case 0x1BE: set_op_word(OPA, AW + B); break;
        case 0x1BF: { uint16_t r = A + B; set_op_byte(OPA, r); set_op_byte(OPB, r >> 8); break; }
        default:                          /* 0-0x15A: perform an action */
            set_ctx_pc(CTX, ptr2off(game->pc));
            do_action();
            if (game->err && ctx_loop(CTX) != 0xFF) {
                set_ctx_loop(CTX, 0xFF);
                goto reload;
            }
            if (ctx_orderer(CTX) != 0xFF && game->cur_actor->fail != -1) {
                game->arg = ctx_orderer(CTX);
                ctx_push_registers(game->code + game->cur_actor->fail, 1);
                goto reload;
            }
            goto after_action;
        }
        continue;
after_action:                             /* LAB_0001278a */
        if (mode == 1 && game->err) goto cont;
        if (action_ends_turn()) {
            if (mode != 2) return 1;
        }
        if (game->err == 0) { start_post_routine(6); goto reload; }
        goto cont;
    }
yield:
    set_ctx_pc(CTX, ptr2off(game->pc));
    game->stop = 0;
    return 0;
}
