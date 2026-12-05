/* Mac Hobbit 1.1 port: rooms and the object tree (FUN_0001a60e..jt_75 in CODE 2).
 * The record layouts are in records.h. Objects in the same place form a list
 * (room_first / obj_first, then obj_next), ordered by their relation to the holder (carried by, in, on, under). */
#include "mem.h"
#include "hobbit.h"


/* room_exit_count (f_1a60e) and room_exit (f_1a63a) are in records.h */
static int room_lit(int16_t r) { return (room_flags(r) & RF_LIT) != 0; }  /* f_1a662 */

static int room_has_door(int16_t room, int16_t door)   /* f_1a698: has the room an exit through door? */
{
    for (int i = 0; i < room_exit_count(room); i++)
        if (exit_room(room_exit(room, i)) != 0 && exit_door(room_exit(room, i)) == (uint8_t)door) return 1;
    return 0;
}

addr room_text(int16_t r) { return room_exit(r & 0xFF, room_exit_count(r & 0xFF)); }   /* jt_5F: room text */

uint8_t room_of(int16_t o)                  /* jt_60: the room an object is in */
{
    int in_room;
    do { in_room = obj_flags(o) & OF_IN_ROOM; o = obj_location(o); } while (!in_room);
    return o;
}

uint8_t container_of(int16_t o)                  /* jt_61: containing object, or FF */
{
    return (obj_flags(o) & OF_IN_ROOM) ? 0xFF : obj_location(o);
}

static int obj_relation(int16_t o) { return obj_flags(o) & OF_RELATION; }  /* f_1a7b8 */

/* find the insertion point for o in the sibling list starting at game->list_cur */
static void find_insert_point(int16_t o)  /* f_1a7ec */
{
    game->list_prev = 0xFF;
    for (; game->list_cur != 0xFF; game->list_cur = obj_next(game->list_cur)) {
        if (obj_relation(game->list_cur) <= obj_relation(o & 0xFF)) break;
        game->list_prev = game->list_cur;
    }
    for (;;) {
        if ((uint8_t)o <= game->list_cur || obj_relation(game->list_cur) != obj_relation(o & 0xFF)) {
            set_obj_next(o, game->list_cur);
            return;
        }
        game->list_prev = game->list_cur;
        game->list_cur = obj_next(game->list_cur);
    }
}

static void obj_unlink(int16_t o)            /* f_1a8ea: unlink o from its parent's list */
{
    uint8_t ob = o;
    game->list_cur = container_of(ob);
    if (game->list_cur == 0xFF) game->list_cur = room_first(room_of(ob));
    else game->list_cur = obj_first(game->list_cur);
    game->list_prev = 0xFF;
    while (game->list_cur != ob) {
        game->list_prev = game->list_cur;
        game->list_cur = obj_next(game->list_cur);
    }
    if (game->list_prev == 0xFF) {
        game->list_cur = container_of(ob);
        if (game->list_cur == 0xFF) set_room_first(room_of(ob), obj_next(ob));
        else set_obj_first(game->list_cur, obj_next(ob));
    } else
        set_obj_next(game->list_prev, obj_next(ob));
    set_obj_next(ob, 0xFF);
}

void move_into_object(int16_t o, int16_t into)       /* jt_62: put o into an object */
{
    uint8_t ob = o, in = into;
    obj_unlink(ob);
    game->list_cur = obj_first(in);
    find_insert_point(ob);
    if (game->list_prev == 0xFF) set_obj_first(in, ob);
    else set_obj_next(game->list_prev, ob);
    set_obj_flags(ob, obj_flags(ob) & ~OF_IN_ROOM);
    set_obj_location(ob, in);
}

void move_to_room(int16_t o, int16_t room)       /* jt_63: put o into a room */
{
    uint8_t ob = o, r = room;
    obj_unlink(ob);
    if (SHADOWS) set_obj_flags(ob, obj_flags(ob) | OF_IN_ROOM);   /* keeps the rest */
    else set_obj_flags(ob, (obj_flags(ob) & (OF_ALIAS | OF_SEE_THROUGH)) + OF_IN_ROOM);
    game->list_cur = room_first(r);
    find_insert_point(ob);
    if (game->list_prev == 0xFF) set_room_first(r, ob);
    else set_obj_next(game->list_prev, ob);
    set_obj_location(ob, r);
}

/* is p (o's container) see-through for o? */
static int see_through(int16_t o, int16_t p)  /* f_1ad1c */
{
    if ((uint8_t)p == 0xFF) return 0;
    if (!(obj_flags(o) & OF_SEE_THROUGH) && !is_dead(p & 0xFF) && !is_open(p & 0xFF)) return 0;
    return 1;
}

static uint8_t outer_container(int16_t o)         /* f_1ad92: outermost visible container */
{
    uint8_t x = o, p;
    int r;
    do { p = container_of(x); r = see_through(x, p); x = p; } while (r);
    return p;
}

int status_bits(int16_t o, int16_t m) { return m & obj_status(o); }  /* jt_66 */
int is_dead(int16_t o) { return status_bits(o & 0xFF, ST_DEAD); }      /* jt_64: dead */
int is_open(int16_t o) { return status_bits(o & 0xFF, ST_OPEN); }  /* jt_65 */
int is_present(int16_t o) { return status_bits(o & 0xFF, ST_PRESENT); }  /* jt_67 */
int is_animate(int16_t o) { return status_bits(o & 0xFF, ST_ANIMATE); }  /* jt_68 */
uint8_t alias_target(int16_t o) { return obj_alias(o); }  /* jt_69 */
int is_alias(int16_t o) { return obj_flags(o) & OF_ALIAS; }  /* jt_6A */
void set_status_bits(int16_t o, int16_t m) { set_obj_status(o, obj_status(o) | m); }  /* jt_70 */
void clear_status_bits(int16_t o, int16_t m) { set_obj_status(o, obj_status(o) & ~m); }  /* jt_71 */

int can_see(int16_t o)                      /* jt_6B: can o see (is there light)? */
{
    uint8_t x = o;
    if (!status_bits(x, ST_NEEDS_LIGHT)) return 1;
    if (outer_container(x) == 0xFF && room_lit(room_of(x))) return 1;
    addr lights = game->var[V_LIGHTS];
    if (lights)
        for (uint8_t i = 0; rb(lights + i); i++)
            if (can_reach(x, rb(lights + i)) && status_bits(rb(lights + i), ST_LIGHT)) return 1;
    return 0;
}

addr obj_handlers(int16_t o)                     /* jt_6D: the object's handler list */
{
    addr p = OBJ(o);
    if (is_alias(o & 0xFF)) p = OBJ(alias_target(o & 0xFF));
    return p + 0xB;
}

/* can a1 reach a2? */
int can_reach(int16_t a1, int16_t a2)  /* jt_6C */
{
    uint8_t a = a1, x = a2;
    for (;;) {
        if (x == a) return 1;
        if (!is_present(x)) return 0;
        uint8_t p = container_of(x);
        int r = see_through(x, p);
        x = p;
        if (!r) {
            if ((p == a || outer_container(a) == (uint8_t)a2 || outer_container(a) == p) && are_near(a, (uint8_t)a2))
                return 1;
            return 0;
        }
    }
}

int are_near(int16_t a1, int16_t a2)         /* jt_6E: same room, or one is a door of the other's room */
{
    uint8_t a = a1, b = a2;
    if (room_of(a) == room_of(b)) return 1;
    if (room_has_door(room_of(a), b)) return 1;
    return room_has_door(room_of(b), a);
}

int is_inside(int16_t a1, int16_t a2)         /* jt_6F: is a1 (indirectly) inside a2? */
{
    uint8_t a = a1;
    for (;;) {
        if (container_of(a) == 0xFF) return 0;
        if (container_of(a) == (uint8_t)a2) return 1;
        a = container_of(a);
    }
}

/* does the noun phrase at game->phrase match the name text p? */
int name_matches(addr p, int16_t mode)  /* jt_72 */
{
    int matched = 0;
    while (word_class(word_ref_at(game->phrase)) == 7) game->phrase += 2;
    for (; p; p = text_skip(p, mode)) {
        addr np = game->phrase;
        if (is_text_end(rb(np))) break;
        if (rb(p) > 0x5F && word_at(p) == word_at(np)) { matched = 1; game->phrase = np + 2; }
    }
    text_stack_free();
    if (!matched) return 0;
    addr np = game->phrase;
    return is_text_end(rb(np)) || word_at(np) == game->w_and || word_at(np) == game->w_but ||
           word_class(word_ref_at(np)) == 7;
}

int is_text_end(int16_t c) { return (uint8_t)c >= 0x1C && (uint8_t)c <= 0x1F; }  /* jt_73 */

addr obj_name(int16_t o)                     /* jt_74: the object's name text */
{
    addr p = obj_handlers(o & 0xFF);
    return p + rb(p) * 2 + 1;
}

/* print an object's name (mode 1: with "the"; flags 0x40: "your" for the player;
 * Shadows names the player like anyone else) */
void print_name(int16_t a1, int16_t o, int16_t flags)  /* jt_75 */
{
    uint8_t x = o;
    if (x == 0xFF) x = 0;
    addr p = obj_name(x);
    if (x == PLAYER && !SHADOWS) {
        print_word((flags & 0x40) ? game->w_your : game->w_you);
        return;
    }
    if (a1 == 1 && rb(p) > 0x5F && word_class(word_ref_at(p)) == 8) {
        p = text_skip(p, 0);
        print_word(game->w_the);     /* "the" */
    }
    print_text_mode(p, flags);
}
