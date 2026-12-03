/* Mac Hobbit 1.1 port: the global state and its initial values.
 *
 * The table pairs every field of struct game with the A5 global it replaces;
 * game_init copies the start-up value of each from CODE 256 (loaded into M[]
 * at 0x15138 with its relocations by mem_init). */
#include <stddef.h>
#include <string.h>
#include "mem.h"
#include "game.h"

static struct game the_game;
struct game *game = &the_game;

#define F(f, a) { offsetof(struct game, f), sizeof(((struct game *)0)->f), a }
static const struct { size_t off, size; addr a; } globals[] = {
    F(quit, 0x15138),
    F(rng, 0x1513a),
    F(db, 0x15148),
    F(db_top, 0x15146),
    F(db_errors, 0x15144),
    F(letters, 0x1514c),
    F(suffixes, 0x15150),
    F(abbrevs, 0x15154),
    F(base, 0x15158),
    F(code, 0x1515c),
    F(verbs, 0x15160),
    F(verb_index, 0x15164),
    F(rooms, 0x15168),
    F(room_index, 0x1516c),
    F(objs, 0x15170),
    F(obj_index, 0x15174),
    F(heap, 0x15178),
    F(action_table, 0x1517c),
    F(n_verbs, 0x151b0),
    F(n_objs, 0x151b2),
    F(obj_len, 0x151b4),
    F(room_len, 0x151b6),
    F(n_actors, 0x151b8),
    F(code_len, 0x151ba),
    F(heap_free, 0x15928),
    F(actor_idx, 0x1593c),
    F(actor, 0x156ce),
    F(ctx, 0x15932),
    F(pc, 0x1593e),
    F(op, 0x156c4),
    F(opa, 0x156c6),
    F(opb, 0x156ca),
    F(arg, 0x1593a),
    F(handler, 0x1592e),
    F(verb, 0x1520e),
    F(skip_rest, 0x1523a),
    F(reacting, 0x1523c),
    F(stop, 0x1523e),
    F(n_matched, 0x15240),
    F(err_obj, 0x15242),
    F(err, 0x15244),
    F(err_msg, 0x15246),
    F(other_idx, 0x15f2c),
    F(other_ctx, 0x15f2e),
    F(str_dst, 0x1513e),
    F(to_str, 0x15142),
    F(col, 0x1524a),
    F(cap, 0x1524c),
    F(brk, 0x1524e),
    F(xlat, 0x15250),
    F(stop_at, 0x15512),
    F(printing, 0x15514),
    F(saved_printing, 0x15516),
    F(in_synonyms, 0x15518),
    F(text_stack, 0x1551a),
    F(text_depth, 0x1551e),
    F(text_p, 0x15f5c),
    F(text_mode, 0x15f60),
    F(width, 0x159cc),
    F(dict_entry, 0x1592a),
    F(dict_p, 0x15f52),
    F(dict_end, 0x15f56),
    F(word_len, 0x15f5a),
    F(list_prev, 0x15520),
    F(list_cur, 0x15521),
    F(phrase, 0x15522),
    F(tok_p, 0x15526),
    F(pend_tok, 0x1552a),
    F(node, 0x1552e),
    F(nodes, 0x15532),
    F(pending, 0x15536),
    F(phrase_len, 0x1553a),
    F(verb_no, 0x1553c),
    F(noun_seen, 0x1553e),
    F(prev_len, 0x15540),
    F(word_entry, 0x15542),
    F(code_out, 0x15942),
    F(last_ch, 0x15f1e),
    F(quote, 0x15f62),
    F(in_pos, 0x15f64),
    F(tok_type, 0x15f66),
    F(input, 0x15f68),
    F(tokens, 0x15fe8),
    F(tree, 0x15fec),
    F(w_and, 0x151e4),
    F(w_but, 0x151e6),
    F(w_containing, 0x151e8),
    F(w_down, 0x151ea),
    F(w_east, 0x151ec),
    F(w_from, 0x151ee),
    F(w_north, 0x151f0),
    F(w_northeast, 0x151f2),
    F(w_northwest, 0x151f4),
    F(w_of, 0x151f6),
    F(w_out, 0x151f8),
    F(w_someone, 0x151fa),
    F(w_south, 0x151fc),
    F(w_southeast, 0x151fe),
    F(w_southwest, 0x15200),
    F(w_the, 0x15202),
    F(w_to, 0x15204),
    F(w_up, 0x15206),
    F(w_west, 0x15208),
    F(w_you, 0x1520a),
    F(w_your, 0x1520c),
};

void game_init(void)
{
    uint8_t *g = (uint8_t *)game;
    for (size_t i = 0; i < sizeof globals / sizeof *globals; i++) {
        addr a = globals[i].a;
        uint8_t b = rb(a);
        int16_t w = sw(a);
        uint32_t l = rl(a);
        switch (globals[i].size) {
        case 1: memcpy(g + globals[i].off, &b, 1); break;
        case 2: memcpy(g + globals[i].off, &w, 2); break;
        case 4: memcpy(g + globals[i].off, &l, 4); break;
        }
    }
    for (int i = 0; i < N_MSGS; i++) game->msg[i] = rl(0x15180 + 4 * i);
    for (int i = 0; i < N_VARS; i++) game->var[i] = rl(0x151bc + 4 * i);
    for (int i = 0; i < 257; i++) game->ctype[i] = rb(0x1555c + i);
}
