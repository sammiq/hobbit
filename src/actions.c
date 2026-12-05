/* Mac Hobbit 1.1 port: the action machinery (FUN_00012c0a..FUN_00013e36) and
 * the actor helpers in CODE 2 (FUN_0001950e..print_message_n).
 *
 * An action (opcode below 0x15B) is tried against operand A and B. When an
 * operand is unset (FF) every object is tried in turn, filtered by the noun
 * phrase the player typed (operand word = offset of the parsed phrase). For
 * each candidate the handler is the action table entry, or the object's own
 * handler for that action; its pre-check routine decides whether it applies.
 *
 * Shadows (SHADOWS): the subject() stands for the actor in a few places, so that
 * object 0's actions are the player's; reports are in the third person; and
 * fail_with keeps the operands of the context that failed for the explanation.
 */
#include <stdio.h>
#include "mem.h"
#include "hobbit.h"

#define W_AND      game->w_and
#define W_BUT      game->w_but
#define W_CONTAINING game->w_containing
#define W_FROM     game->w_from
#define W_OF       game->w_of
#define W_OUT      game->w_out
#define W_THE      game->w_the
#define W_TO       game->w_to

#define OPA   game->opa
#define OPB   game->opb
#define CTX   game->ctx
#define ISVERB (game->op < game->n_verbs)

static void set_handler(void) { game->handler = action_handler(game->op); }

int try_operand_a(void)                         /* f_12c0a: try operand A */
{
    uint16_t i = 0, first = 0xFF, firstb = 0xFF;
    uint8_t lim = game->n_objs, bsave = op_byte(OPB);
    set_handler();
    if (ISVERB && verb_needs_light() && !can_see(game->actor))
        return fail_with(game->msg[MSG_TOO_DARK], 0xFF);
    if (ISVERB) { if (verb_no_a()) return try_operand_b(); }
    else if ((handler_flags(game->handler) & HF_A) == 0) return try_operand_b();
    game->n_matched = 0;
    if (op_byte(OPA) != 0xFF) {
        if (!can_be_a(0, op_byte(OPA))) return 0;
        game->n_matched = 1;
        return try_operand_b();
    }
    if (ISVERB) {
        if (!verb_a_animate()) { if (verb_a_inanimate()) i = var_byte(V_FIRST_THING); }
        else lim = var_byte(V_FIRST_THING);
    }
    if (ctx_loop(CTX) != 0xFF) {
        if (CRACK && ctx_loop(CTX) < i) set_ctx_loop(CTX, i);   /* never below the start */
        i = ctx_loop(CTX);
    }
    while (i < lim) {
        uint8_t c = i;
        int try = 0;
        if (op_word(OPA) == 0) try = 1;
        else {
            game->phrase = off2ptr(op_word(OPA)) + 2;
            if (phrase_matches(i)) { if (firstb == 0xFF) firstb = i; try = 1; }
        }
        if (try && can_be_a(ISVERB, i)) {
            if (first == 0xFF) first = i;
            game->n_matched++;
            set_op_byte(OPA, c == 0 ? PLAYER : c);
            set_op_byte(OPB, bsave);
            if (try_operand_b()) {
                if (!SHADOWS) set_op_byte(OPA, c == 0 ? PLAYER : c);
                if (ctx_loop(CTX) != 0xFF) {
                    set_ctx_loop(CTX, c + 1);
                    set_ctx_pc(CTX, ctx_insn(CTX));
                }
                return 1;
            }
        }
        i = (uint8_t)(c + 1);
    }
    set_handler();
    set_op_byte(OPA, first == 0xFF ? firstb : first);
    return 0;
}

int try_operand_b(void)                         /* f_12e6a: try operand B */
{
    uint16_t i = 0, first = 0xFF, firstb = 0xFF;
    uint8_t lim = game->n_objs;
    if (ISVERB) { if (verb_no_b()) return run_pre_check(); }
    else if ((handler_flags(game->handler) & HF_B) == 0) return run_pre_check();
    if (op_byte(OPB) != 0xFF)
        return can_be_b(op_byte(OPB)) && run_pre_check();
    if (ISVERB) {
        if (!verb_b_animate()) { if (verb_b_inanimate()) i = var_byte(V_FIRST_THING); }
        else lim = var_byte(V_FIRST_THING);
    }
    while (i < lim) {
        uint8_t c = i;
        int try = 0;
        if (op_word(OPB) == 0) try = 1;
        else {
            game->phrase = off2ptr(op_word(OPB)) + 2;
            if (phrase_matches(i)) { if (firstb == 0xFF) firstb = i; try = 1; }
        }
        if (try && can_be_b(i)) {
            if (first == 0xFF) first = i;
            set_op_byte(OPB, c == 0 ? PLAYER : c);
            if (run_pre_check()) {
                if (!SHADOWS) set_op_byte(OPB, c == 0 ? PLAYER : c);
                return 1;
            }
        }
        i = (uint8_t)(c + 1);
    }
    set_op_byte(OPB, first == 0xFF ? firstb : first);
    return 0;
}

/* can operand A be object a2 (a2 = 0: the player)?  verb = 1 skips the checks */
int can_be_a(int16_t verb, int16_t a2)  /* f_12ffa */
{
    uint8_t x = a2;
    if (x == 0) x = PLAYER;
    game->handler = action_handler(game->op);
    if (!ctx_insn_skips_objects(CTX)) {   /* object's own handlers */
        addr p = obj_handlers(x), q = p + 1;
        for (int16_t n = rb(p); n > 0; n--, q += 2)
            if (rb(q) == game->op) { game->handler = action_handler(rb(q + 1)); break; }
    }
    if (!reach_for_verb(SHADOWS ? subject() : game->actor, x)) return 0;
    if (verb) return 1;
    uint8_t h = handler_flags(game->handler);
    if (!is_animate(x)) {
        if (ISVERB) return !verb_a_animate();
        return (h & HF_A) != 0x20;
    }
    if (ISVERB) return !verb_a_inanimate();
    return (h & HF_A) != 0x10;
}

int can_be_b(int16_t a)                    /* f_13142: can operand B be object a? */
{
    uint8_t x = a;
    if (x == 0) x = PLAYER;
    if (!reach_for_verb(game->actor, x)) return 0;
    uint8_t h = ISVERB ? 0 : handler_flags(game->handler);
    if (!is_animate(x)) {
        if (ISVERB) return !verb_b_animate();
        return (h & HF_B) != 8;
    }
    if (ISVERB) return !verb_b_inanimate();
    return (h & HF_B) != 4;
}

int reach_for_verb(int16_t a1, int16_t a2)       /* f_13202: can actor a1 reach object a2? */
{
    if ((!ISVERB || verb_needs_reach()) && !can_reach(a1 & 0xFF, a2 & 0xFF)) return 0;
    return 1;
}

uint16_t word_at(addr p) { return word_ref_at(p) & 0x1FFF; }  /* jt_0D */

/* does the noun phrase at game->phrase describe object a ("X and Y", "all but X") */
int phrase_matches(int16_t a)  /* f_13258 */
{
    int r = 1;
    for (;;) {
        if (!r) return 0;
        addr p = game->phrase;
        if (is_text_end(rb(p))) return 1;
        if (word_at(p) == W_BUT) {
            game->phrase = p + 2;
            for (;;) {
                if (is_text_end(rb(game->phrase))) return 1;
                if (noun_matches(a & 0xFF)) return 0;
                while (!is_text_end(rb(game->phrase)) && word_at(game->phrase) != W_AND)
                    game->phrase += 2;
                if (word_at(game->phrase) == W_AND) game->phrase += 2;
            }
        }
        r = noun_matches(a & 0xFF);
    }
}

/* one noun ("X", "X of/from/out Y", "X containing Y") */
int noun_matches(int16_t a)  /* f_13326 */
{
    uint8_t who = CRACK ? subject() : game->actor;
    if (who != PLAYER || reach_for_verb(who, a & 0xFF) || (a & 0xFF) == 0) {
        int r = word_class(word_at(game->phrase)) == 7 ? 1 : name_matches(obj_name(a & 0xFF), 0);
        uint16_t u;
        do {
            for (;;) {
                if (!r) return 0;
                addr p = game->phrase;
                if (is_text_end(rb(p)) || word_at(p) == W_AND || word_at(p) == W_BUT) return 1;
                uint16_t w = word_at(p);
                if (w == W_OF || w == W_FROM || w == W_OUT) break;
                if (w != W_CONTAINING) return 0;
                for (a = 1; (uint16_t)a < game->n_objs; a = (uint8_t)(a + 1))
                    if ((r = name_matches(obj_name(a), 0))) break;
                if ((uint16_t)a == game->n_objs) return 0;
            }
            do {
                u = container_of(a & 0xFF);
                a = u & 0xFF;
                if ((u & 0xFF) == 0xFF) break;
                r = name_matches(obj_name(u & 0xFF), 0);
            } while (!r);
        } while ((u & 0xFF) != 0xFF);
    }
    return 0;
}

/* other actors who can see the current actor react to its action */
void others_react(void)  /* f_13500 */
{
    uint16_t idx = game->actor_idx, op = game->op;
    struct actor *cur = game->cur_actor;
    addr ctx = game->ctx, h = game->handler;
    uint32_t opa = game->opa, opb = game->opb;
    uint8_t actor = game->actor;
    game->reacting = 1;
    for (game->actor_idx = 0; game->actor_idx < game->n_actors; game->actor_idx++) {
        if (is_dead(PLAYER)) break;
        int16_t i = game->actor_idx;
        struct actor *a = &game->actors[i];
        game->actor = a->obj;
        if (!is_dead(game->actor) && game->actor != actor && can_reach(game->actor, actor) &&
            (game->actor != PLAYER || i == 0)) {
            game->cur_actor = a;
            if (a->react != -1) {
                ctx_push_registers(game->code + a->react, 2);
                run_actor();
            }
        }
    }
    game->reacting = 0;
    game->op = op; game->opa = opa; game->opb = opb; game->actor = actor;
    game->handler = h; game->ctx = ctx; game->cur_actor = cur; game->actor_idx = idx;
}

/* report a completed action: "Thorin opens the door." */
void report_action(void)  /* f_138ec */
{
    if (!game->printing) return;
    if (verb_silent()) return;
    uint8_t who = SHADOWS ? subject() : game->actor;
    if (who == PLAYER) print_char('\n');
    print_name(1, who, 2);
    print_verb(op_byte(OPB) == 0xFF && !verb_no_b() ? 0x81 : 0, who, SHADOWS);
    print_cstr(CSTR_STOP_NL);
}

/* report a failed action */
void report_failure(void)  /* f_1398c */
{
    if (!game->printing || game->err == 5) return;
    if (ctx_insn_skips_objects(CTX)) return;
    if (game->err == 4) game->op = opcode_at(off2ptr(ctx_insn(CTX)));
    if (ISVERB) { use_message_window(); explain_failure(); use_main_window(); }
}

static void restore_error_object(void)  /* f_13cca */
{
    if (game->fail_saved) {                /* Shadows: the operands fail_with kept */
        set_op_byte(OPA, game->fail_a);
        set_op_byte(OPB, game->fail_b);
    }
    if (game->err_obj != 0xFF) set_op_byte(OPA, game->err_obj);
}

/* "you can't see the X" for an unmatched noun phrase */
static void report_unseen(addr phrase, int16_t mode)  /* f_13ce8 */
{
    if (phrase == 0) print_text(game->msg[MSG_CANT_SEE_ANYTHING]);
    else {
        game->phrase = phrase + 2;
        if (name_matches(room_text(room_of(game->actor)), 1)) {
            print_text(game->msg[MSG_UNFORTUNATELY_CANT]);
            print_verb(mode, PLAYER, 0);
            print_word(W_THE);
            print_text(phrase + 2);
            print_cstr(CSTR_STOP_NL);
            return;
        }
        print_text(game->msg[MSG_CANT_SEE_ANY]);
        print_text(phrase + 2);
    }
    print_word(W_TO);
    print_verb(mode, PLAYER, 0);
    print_cstr(CSTR_STOP_NL);
}

void explain_failure(void)  /* f_139f6 */
{
    if (!verb_no_a()) {
        if (op_byte(OPA) == 0xFF ||
            ((game->actor == PLAYER || ctx_orderer(CTX) != 0xFF) && op_word(OPA) == 0)) {
            if (!verb_silent() || verb_needs_reach()) { report_unseen(off2ptr(op_word(OPA)), 1); return; }
        } else {
            if (game->n_matched > 1) {
                print_text(game->msg[MSG_CANT]);
                print_verb(1, PLAYER, 0);
                print_text(game->msg[MSG_ANY_OF]);
                print_name(1, op_byte(OPA), 0x42);
                print_cstr(CSTR_STOP_NL);
                return;
            }
            if (game->n_matched == 1 && !verb_no_b() &&
                (op_byte(OPB) == 0xFF ||
                 ((game->actor == PLAYER || ctx_orderer(CTX) != 0xFF) && op_word(OPB) == 0))) {
                report_unseen(off2ptr(op_word(OPB)), 2);
                return;
            }
        }
    }
    if (!verb_silent()) {
        print_text(subject() == PLAYER && !CRACK ? game->msg[MSG_TRY_TO] : game->msg[MSG_TRIES_TO]);
        if (op_byte(OPB) == 0xFF && !verb_no_b()) {
            print_verb(0x81, PLAYER, 0);
            if (op_word(OPB) != 0 && !verb_no_b()) {
                if (verb_b_inanimate()) print_word(W_THE);
                print_text_mode(off2ptr(op_word(OPB)) + 2, 2);
            }
        } else
            print_verb(0, PLAYER, 0);
        print_word(game->w_but);      /* "but" */
        restore_error_object();
        if (game->err == 2) print_text(game->err_msg);
        else if (game->err == 3) { print_text(game->msg[MSG_CANT]); print_cstr(CSTR_STOP_NL); }
        else if (game->err == 4) { set_op_byte(OPA, op_byte(ctx_reg(CTX, 3))); print_text(game->msg[MSG_STOPS]); }
    } else {
        restore_error_object();
        if (game->actor == PLAYER) print_text(game->err == 2 ? game->err_msg : game->msg[MSG_DONT_BE_SILLY]);
        else if (ctx_orderer(CTX) != 0xFF) { set_op_byte(OPA, ctx_orderer(CTX)); print_text(game->msg[MSG_FUNNY_LOOK]); }
    }
    game->fail_saved = 0;
}

/* should the current actor's doings be shown? */
void update_visibility(void)  /* jt_11 */
{
    uint8_t who = SHADOWS ? subject() : game->actor;
    if (var_byte(V_SHOW_ALL) == 0 && who != PLAYER) {
        game->printing = can_reach(who, PLAYER) && can_see(PLAYER);
    } else
        game->printing = 1;
}

/* ---- CODE 2: questions about other actors' current contexts ---- */

static int find_actor_context(void)  /* f_1950e */
{
    game->other_idx = actor_index(op_byte(OPA));
    if (game->other_idx == -1) return 0;
    game->other_ctx = off2ptr(game->actors[game->other_idx].ctx);
    if (op_byte(OPA) == game->actor) game->other_ctx = off2ptr(ctx_parent(game->other_ctx));
    return 1;
}

static int match_b(uint16_t v)
{
    game->other_idx = v;
    if (op_byte(OPB) == 0xFF) set_op_byte(OPB, v);
    return game->other_idx == op_byte(OPB);
}

int actor_doing_action(void) { return find_actor_context() && match_b(opcode_at(off2ptr(ctx_insn(game->other_ctx)))); }  /* jt_4A: doing action B? */
int actor_doing_with_a(void) { return find_actor_context() && match_b(op_byte(ctx_opa(game->other_ctx))); }               /* jt_4B: with A = B? */
int actor_doing_with_b(void) { return find_actor_context() && match_b(op_byte(ctx_opb(game->other_ctx))); }             /* jt_4C: with B = B? */

/* 0x177: give actor A the order in string B (it runs as its new top context) */
void give_order(void)  /* jt_4D */
{
    int16_t i;
    if (op_word(OPB) == 0 || (i = actor_index(op_byte(OPA))) == -1 || is_dead(op_byte(OPA))) return;
    addr c = ctx_new();
    addr s = off2ptr(op_word(OPB));
    int16_t n = str_len(s) - 2;
    if (trace) { fprintf(stderr, "[order %02x:", op_byte(OPA)); for (int k = 0; k < n; k++) fprintf(stderr, " %02x", rb(s + 2 + k)); fprintf(stderr, "]\n"); }
    addr code = heap_realloc(0, n);
    set_ctx_pc(c, ptr2off(code));
    set_ctx_order_code(c, ptr2off(code));
    for (int16_t k = 0; k < n; k++) wb(code + k, rb(s + 2 + k));
    set_ctx_orderer(c, SHADOWS ? subject() : game->actor);
    /* insert below the orders already waiting (contexts with an ordering actor) */
    addr p = off2ptr(game->actors[i].ctx), prev = 0;
    for (; p && ctx_orderer(p) != 0xFF; p = off2ptr(ctx_parent(p))) prev = p;
    set_ctx_parent(c, ptr2off(p));
    if (!prev) game->actors[i].ctx = ptr2off(c);
    else ww(prev, ptr2off(c));
}

void fail_actor(void)                          /* jt_4E: make actor A's current action fail (kind 4) */
{
    int16_t i = actor_index(op_byte(OPA));
    if (i == -1) return;
    addr c = off2ptr(game->actors[i].ctx);
    set_ctx_flag(c, SHADOWS && ctx_insn_skips_objects(CTX) ? 5 : 4);
    if (op_byte(OPB) == 0xFF) set_op_byte(OPB, SHADOWS ? subject() : game->actor);
    set_op_byte(ctx_reg(c, 3), op_byte(OPB));
}

int fail_with(addr msg, int16_t obj)          /* jt_4F: fail with a message */
{
    game->err = 2;
    game->err_msg = msg;
    game->err_obj = obj;
    if (SHADOWS) {                         /* Shadows' jt_51 */
        game->fail_a = op_byte(ctx_reg(CTX, 1));
        game->fail_b = op_byte(ctx_reg(CTX, 2));
        game->fail_saved = 1;
    }
    return 0;
}

void print_number(int16_t n, int16_t space)      /* jt_50: print a number */
{
    char buf[16];
    snprintf(buf, sizeof buf, space ? " %d" : "%d", n);
    for (char *p = buf; *p; p++) print_char(*p);
}

void print_message_n(void)                          /* jt_51: print message number A of block 1 */
{
    addr p = game->code;
    for (;;) {
        uint8_t c = op_byte(OPA);
        set_op_byte(OPA, c - 1);
        if (c == 0) break;
        for (addr q = p; q; q = text_skip(q, 0)) p = q + 1;
    }
    print_text(p);
}
