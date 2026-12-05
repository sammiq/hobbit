/* Mac Hobbit 1.1 port: function prototypes (each definition notes its name in the decompilation) */
#ifndef HOBBIT_H
#define HOBBIT_H
#include "mem.h"
#include "game.h"
#include "records.h"




/* db.c */
void mem_init(const char *resdir);
void actors_from_bytes(const uint8_t *p);
void actors_to_bytes(uint8_t *p);
void fatal(const char *msg);
void rng_step(void);
uint16_t random_below(int16_t n);
void heap_init(void);
void heap_free(addr p);
addr heap_realloc(addr p, int16_t n);
addr str_append(addr s, int16_t c);
addr str_append_terminated(addr s, int16_t c);
void str_remove(addr s, int16_t c);
void str_drop_last(addr s);
uint16_t str_index(addr s, int16_t c);
void db_load(const char *path);
void lookup_program_words(void);
int game_save(const char *name);
int game_restore(const char *name);
int ending_write(const char *name, addr list);
int ending_read(const char *name, addr list);

/* interp.c */
addr verb_rec(void);
void print_verb(int16_t a1, int16_t a2, int16_t suffix);
void menu_output(int on);
uint16_t direction_word(int16_t n);
int verb_silent(void), verb_needs_light(void), verb_needs_reach(void), verb_a_inanimate(void), verb_a_animate(void),  /* f_10e68 */
    verb_b_inanimate(void), verb_b_animate(void), verb_no_a(void), verb_no_b(void);
addr handler_post(void);
addr handler_pre(void);
int action_ends_turn(void);
int16_t actor_index(int16_t obj);
addr ctx_new(void);
addr ctx_push(addr code, int16_t kind);
addr ctx_push_operands(addr code, int16_t kind);
void ctx_push_registers(addr code, int16_t kind);
void ctx_free(addr c);
void run_turn(void);
void run_actor(void);
void do_action(void);
void start_post_routine(int16_t kind);
int run_pre_check(void);
uint16_t opcode_at(addr p);
int interpret(void);
extern int trace;          /* HTRACE set: log each instruction to stderr */

/* actions.c */
int try_operand_a(void), try_operand_b(void);
int can_be_a(int16_t verb, int16_t a2);
int can_be_b(int16_t a);
int reach_for_verb(int16_t a1, int16_t a2);
uint16_t word_at(addr p);
int phrase_matches(int16_t a);
int noun_matches(int16_t a);
void others_react(void);
void report_action(void);
void report_failure(void);
void explain_failure(void);
void update_visibility(void);
int actor_doing_action(void), actor_doing_with_a(void), actor_doing_with_b(void);
void give_order(void);
void fail_actor(void);
int fail_with(addr msg, int16_t obj);
void print_number(int16_t n, int16_t space);
void print_message_n(void);

/* text.c */
addr dict_decode_entry(addr p);
int add_suffix(addr entry, addr buf);
addr dict_lookup(addr word);
addr dict_word(uint16_t off);
int16_t word_class(int16_t ref);
uint16_t word_ref_at(addr p);
void text_stack_free(void);
addr text_skip(addr p, int16_t mode);
void print_text(addr p);
uint8_t subject(void);
void print_text_mode(addr p, int16_t mode);
void print_cstr(addr s);
void print_word(int16_t ref);
void print_char(int16_t c);
uint8_t to_upper(uint8_t c);
uint8_t to_lower(uint8_t c);
void output_char(int16_t c);

/* objects.c */
addr room_text(int16_t r);
uint8_t room_of(int16_t o);
uint8_t container_of(int16_t o);
void move_into_object(int16_t o, int16_t into);
void move_to_room(int16_t o, int16_t room);
int is_dead(int16_t o), is_open(int16_t o), status_bits(int16_t o, int16_t m), is_present(int16_t o), is_animate(int16_t o);
uint8_t alias_target(int16_t o);
int is_alias(int16_t o);
int can_see(int16_t o);
int can_reach(int16_t a1, int16_t a2);
addr obj_handlers(int16_t o);
int are_near(int16_t a1, int16_t a2);
int is_inside(int16_t a1, int16_t a2);
void set_status_bits(int16_t o, int16_t m);
void clear_status_bits(int16_t o, int16_t m);
int name_matches(addr p, int16_t mode);
int is_text_end(int16_t c);
addr obj_name(int16_t o);
void print_name(int16_t a1, int16_t o, int16_t flags);

/* parser.c */
int read_command(void);
void tokenize(void);
void parse(void);
void nodes_free(addr n);
void compile(addr n);

/* pictures.c */
void pictures_init(const char *datapath);
void picture_save(const char *dir, int room);

/* main.c: the Mac user interface, passed on to the front end (platform.h) */
int read_line(const char *prompt, char *buf, int n);
void wait_key(void);
void output_text(addr s);
void picture_text_char(int16_t c);
void picture_show(int16_t pic, int16_t flag);
void picture_close(void);
void use_message_window(void);
void use_main_window(void);
void printer_switch(int16_t on);
void player_changed(int16_t obj);
void ui_save_ending(addr list);
void ui_load_ending(addr list);
#endif
