/* Mac Hobbit 1.1 port: main loop (CODE1_start) and the Mac user interface
 * (windows, dialogs, Standard File, pictures, printer), passed on to a front end
 * (platform.h: console.c or sdl.c).
 *
 * Usage: hobbit [front-end options] [-t seconds] [-s seed] [datadir]
 *   datadir the directory tools/extract_mac.py made from your Mac disk image:
 *           Hobbit.data and CODE_1.bin, CODE_2.bin, CODE_256.bin, CODE_257.bin
 *           (default: data, or ../data when run from src/)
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

void output_text(addr s) { platform_text((const char *)(M + s)); }   /* jt_31: text into the window */
void wait_key(void) { platform_wait_key(); }            /* jt_30: wait for a key */
void picture_text_char(int16_t c) { (void)c; }        /* jt_32: text for the picture window */
void use_message_window(void) {}                       /* jt_3E: output to the message window */
void use_main_window(void) {}                          /* jt_3F: output to the main window */
void printer_switch(int16_t on) { (void)on; }          /* jt_47: printer on/off */
void player_changed(int16_t obj) { (void)obj; }        /* jt_49 */
void ui_hook_54(addr p) { (void)p; }                   /* jt_54 */
void ui_hook_55(addr p) { (void)p; }                   /* jt_55 */

/* the start/restart dialog (ui_start_dialog): 1 new game, 0 carry on, -1 quit */
static int ui_start_dialog(int16_t why)  /* jt_39 */
{
    if (why == 0xFF) return 1;
    if (why == 2) return platform_ask_yes("Start a new game?") ? 1 : 0;
    return platform_ask_yes("Play again?") ? 1 : -1;
}

static void ui_save_game(int16_t how)            /* jt_53: save */
{
    char name[256], msg[300];
    (void)how;
    platform_ask_file("Save as", name, sizeof name);
    if (!name[0]) return;
    if (!game_save(name)) {
        snprintf(msg, sizeof msg, "Couldn't save %s.", name);
        platform_message(msg);
    }
}

static int ui_restore_game(void)                    /* jt_52: restore */
{
    char name[256], msg[300];
    platform_ask_file("Restore from", name, sizeof name);
    if (!name[0]) return 0;
    if (!game_restore(name)) {
        snprintf(msg, sizeof msg, "Couldn't restore %s.", name);
        platform_message(msg);
        return 0;
    }
    return 1;
}

int main(int argc, char **argv)
{
    const char *dir = NULL;
    char path[1024];
    uint32_t seed = time(NULL);
    if (!platform_init(&argc, argv)) return 1;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-t") && i + 1 < argc) timeout = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-s") && i + 1 < argc) seed = strtoul(argv[++i], 0, 0);
        else dir = argv[i];
    }
    if (!dir) {                            /* data, or ../data from src/ */
        FILE *f = fopen("data/Hobbit.data", "rb");
        dir = f ? "data" : "../data";
        if (f) fclose(f);
    }
    trace = getenv("HTRACE") != NULL;
    if (trace) setvbuf(stdout, NULL, _IONBF, 0);
    snprintf(path, sizeof path, "%s/Hobbit.data", dir);
    FILE *check = fopen(path, "rb");
    if (!check) {
        fprintf(stderr, "Can't find %s: make it from your own copy of the Mac game with\n"
                        "  python3 tools/extract_mac.py YOUR_DISK_IMAGE data\n", path);
        return 1;
    }
    fclose(check);
    mem_init(dir);
    game_init();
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
            game->actors[0].obj = PLAYER;
            heap_init();
        }
        while (!is_dead(PLAYER) && game->quit == 0) {
            run_turn();
            if (var_byte(V_SAVE)) ui_save_game(var_byte(V_SAVE));
            if (var_byte(V_RESTORE) == 2) set_var_byte(V_RESTORE, ui_restore_game() ? 1 : 0);
            set_var_byte(V_SAVE, 0);
        }
    } while (is_dead(PLAYER) || game->quit == 2 || game->quit == 3);
    platform_quit();
    return 0;
}
