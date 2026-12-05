/* Mac Hobbit 1.1 port: main loop (CODE1_start) and the Mac user interface
 * (windows, dialogs, Standard File, pictures, printer), passed on to a front end
 * (platform.h: console.c or sdl.c).
 *
 * Usage: hobbit [front-end options] [-t seconds] [-s seed] [game]
 *   game    the folder tools/extract_mac.py made from your Mac disk image
 *           (game.data and CODE_1.bin, CODE_2.bin, CODE_256.bin, CODE_257.bin),
 *           or its name under data/: hobbit, fellowship1, fellowship2, shadows, crack. By default
 *           the first of these in data/ (or ../data/ when run from src/).
 *   -t n    input time-out in seconds, after which time passes (default 20,
 *           as GVAL "Time_Out_Delay"; 0 = wait for ever)
 *   -s n    random seed (the Mac seeds it from how long the title screen shows)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "mem.h"
#include "hobbit.h"
#include "platform.h"

static int timeout = 20;

void fatal(const char *msg)
{
    fflush(stdout);
    fprintf(stderr, "\n%s\n", msg);
    platform_message(msg);
    exit(1);
}

#ifdef MEMCHECK
void memfault(addr a)
{
    fprintf(stderr, "memory access out of range: %#x\n", a);
    abort();
}
#endif

/* ---- the Mac interface hooks the game calls ---- */

int read_line(const char *prompt, char *buf, int n)
{
    return platform_readline(prompt, buf, n, timeout);
}

/* text into the window (jt_31). In Shadows opcode 0x159 can send it to the
 * Become menu instead, a line at a time: the first line is the menu's title
 * ("You are Frodo."), the others its items ("Become Sam."). Choosing an item
 * typed it as a command, without the full stop (jt_34). */
static char items[MAX_CHARACTERS + 1][40];
static int nitems;

void output_text(addr s)
{
    const char *t = (const char *)(M + s);
    if (!game->to_menu) { platform_text(t); return; }
    int k = (int)strcspn(t, "\n");
    if (k && nitems <= MAX_CHARACTERS) {
        while (k && t[k - 1] == '.') k--;
        snprintf(items[nitems++], sizeof items[0], "%.*s", k, t);
    }
}

/* the menu as the front end shows it: a name for each line (its last word), in
 * the order the names first appeared */
static void show_characters(void)
{
    static char seen[MAX_CHARACTERS][24];
    static int nseen;
    struct characters c = { 0 };
    char name[MAX_CHARACTERS + 1][24];
    for (int i = 0; i < nitems; i++) {
        const char *w = strrchr(items[i], ' ');
        snprintf(name[i], sizeof name[0], "%s", w ? w + 1 : items[i]);
        int j = 0;
        while (j < nseen && strcmp(seen[j], name[i])) j++;
        if (j == nseen && nseen < MAX_CHARACTERS) strcpy(seen[nseen++], name[i]);
    }
    for (int j = 0; j < nseen; j++)
        for (int i = 0; i < nitems; i++) {
            if (strcmp(seen[j], name[i]) || c.n == MAX_CHARACTERS) continue;
            if (i == 0) c.you = c.n;
            strcpy(c.name[c.n], name[i]);
            strcpy(c.command[c.n], i ? items[i] : "");
            c.n++;
            break;
        }
    platform_characters(&c);
}

void menu_output(int on)  /* Shadows' opcode 0x159 (jt_32) */
{
    if (!on && game->to_menu && nitems) show_characters();
    nitems = 0;
    game->to_menu = on;
}
void wait_key(void) { platform_wait_key(); }            /* jt_30: wait for a key */
void picture_text_char(int16_t c) { (void)c; }        /* jt_32: text for the picture window */
/* the Mac's message window: the port has only the one, but The Crack of Doom's
 * print_word spaces words differently there */
void use_message_window(void) { game->in_messages = 1; }   /* jt_3E: output to the message window */
void use_main_window(void) { game->in_messages = 0; }      /* jt_3F: output to the main window */
void printer_switch(int16_t on) { (void)on; }          /* jt_47: printer on/off */
void player_changed(int16_t obj) { (void)obj; }        /* jt_49 */

/* the start/restart dialog (ui_start_dialog): 1 new game, 0 carry on, -1 quit */
static int ui_start_dialog(int16_t why)  /* jt_39 */
{
    if (why == 0xFF) return 1;
    if (why == 2) return platform_ask_yes("Start a new game?") ? 1 : 0;
    return platform_ask_yes("Play again?") ? 1 : -1;
}

static char save_name[64];                          /* hobbit.sav, fellowship1.sav... */
#define ENDING_NAME "fellowship.end"

static void ui_save_game(int16_t how)            /* jt_53: save */
{
    char name[256], msg[300];
    (void)how;
    platform_ask_file("Save as", save_name, name, sizeof name);
    if (!name[0]) return;
    if (!game_save(name)) {
        snprintf(msg, sizeof msg, "Couldn't save %s.", name);
        platform_message(msg);
    }
}

static int ui_restore_game(void)                    /* jt_52: restore */
{
    char name[256], msg[300];
    platform_ask_file("Restore from", save_name, name, sizeof name);
    if (!name[0]) return 0;
    if (!game_restore(name)) {
        snprintf(msg, sizeof msg, "Couldn't restore %s.", name);
        platform_message(msg);
        return 0;
    }
    return 1;
}

/* the end of Fellowship part 1: save the hobbits for part 2 (Fellowship's jt_57) */
void ui_save_ending(addr list)  /* jt_54 */
{
    char name[256], msg[300];
    if (!platform_ask_yes("Would you like to save this ending to Part 1?")) return;
    platform_ask_file("Save ending as", ENDING_NAME, name, sizeof name);
    if (name[0] && !ending_write(name, list)) {
        snprintf(msg, sizeof msg, "Couldn't save %s.", name);
        platform_message(msg);
    }
}

/* the start of part 2: carry on from part 1's ending (Fellowship's jt_58) */
void ui_load_ending(addr list)  /* jt_55 */
{
    char name[256], msg[300];
    if (!platform_ask_yes("Would you like to load an ending from Part 1?")) return;
    platform_ask_file("Load ending from", ENDING_NAME, name, sizeof name);
    if (!name[0]) return;
    int r = ending_read(name, list);
    if (r == 1) return;
    snprintf(msg, sizeof msg, r < 0 ? "Wrong file format." : "Couldn't load %s.", name);
    platform_message(msg);
}

/* the game's files: arg itself or data/arg; with no arg, the first game in data/ */
static int has_game(const char *dir, char *path, size_t n)
{
    static const char *data[] = { "game.data", "Hobbit.data" };   /* (the latter from older tools) */
    for (int i = 0; i < 2; i++) {
        snprintf(path, n, "%s/%s", dir, data[i]);
        FILE *f = fopen(path, "rb");
        if (f) { fclose(f); return 1; }
    }
    return 0;
}

static const char *find_game(const char *arg, char *path, size_t n)
{
    static char dir[1024];
    static const char *games[] = { "", "/hobbit", "/fellowship1", "/fellowship2", "/shadows", "/crack" };
    static const char *roots[] = { "data", "../data" };
    if (arg) {
        if (has_game(arg, path, n)) return arg;
        for (int r = 0; r < 2; r++) {
            snprintf(dir, sizeof dir, "%s/%s", roots[r], arg);
            if (has_game(dir, path, n)) return dir;
        }
        return NULL;
    }
    for (int r = 0; r < 2; r++)
        for (int g = 0; g < 4; g++) {
            snprintf(dir, sizeof dir, "%s%s", roots[r], games[g]);
            if (has_game(dir, path, n)) return dir;
        }
    return NULL;
}

int main(int argc, char **argv)
{
    const char *dir = NULL;
    char path[1100];                       /* a folder (up to 1024) and a file name */
    uint32_t seed = time(NULL);
    if (!platform_init(&argc, argv)) return 1;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-t") && i + 1 < argc) timeout = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-s") && i + 1 < argc) seed = strtoul(argv[++i], 0, 0);
        else dir = argv[i];
    }
    trace = getenv("HTRACE") != NULL;
    if (trace) setvbuf(stdout, NULL, _IONBF, 0);
    const char *arg = dir;
    dir = find_game(arg, path, sizeof path);
    if (!dir) {
        fprintf(stderr, "Can't find %s: make it from your own copy of the Mac game with\n"
                        "  python3 tools/extract_mac.py YOUR_DISK_IMAGE data\n",
                arg ? arg : "a game in data/");
        return 1;
    }
    mem_init(dir);
    game_init();
    platform_title(profile->title);
    snprintf(save_name, sizeof save_name, "%s.sav", profile->id);
    pictures_init(path);
    game->db = DBADDR;                     /* FUN_0001075a: NewPtr(32000) */
    game->width = platform_columns();      /* line width (76 on the Mac) */
    for (uint32_t k = seed & 0xFFFF; k; k--) rng_step();   /* the title screen's seeding */

    int r;
    do {
        r = ui_start_dialog(game->quit);
        game->quit = 0;
        if (r) {
            if (r == -1) break;
            db_load(path);
            lookup_program_words();
            if (game->db_errors) fatal("Aborting with database errors.");
            if (!SHADOWS) game->actors[0].obj = PLAYER;   /* (Shadows' is object 0) */
            heap_init();
        }
        while (!is_dead(PLAYER) && game->quit == 0) {
            run_turn();
            if (var_byte(V_SAVE)) ui_save_game(var_byte(V_SAVE));
            if (SHADOWS) {
                if (var_byte(V_RESTORE)) { ui_restore_game(); set_var_byte(V_RESTORE, 0); }
            } else if (var_byte(V_RESTORE) == 2)
                set_var_byte(V_RESTORE, ui_restore_game() ? 1 : 0);
            set_var_byte(V_SAVE, 0);
        }
    } while (is_dead(PLAYER) || game->quit == 2 || game->quit == 3);
    platform_quit();
    return 0;
}
