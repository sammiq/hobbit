/* Mac Hobbit 1.1 port: what a front end provides (the Mac's user interface).
 *
 * main.c runs the game and calls these; console.c implements them on stdin/stdout
 * (pictures saved as PNG files), sdl.c in an SDL3 window. The calls block, as the
 * Mac's did: a front end runs its own event loop inside them. */
#ifndef PLATFORM_H
#define PLATFORM_H
#include <stdint.h>

/* start up: options the front end understands are removed from argv (*argc);
 * returns 0 on failure */
int platform_init(int *argc, char **argv);
void platform_quit(void);
void platform_title(const char *title);             /* the game's name, once it is known */

/* the game's text, a wrapped line or "\n" at a time (the game wraps at
 * platform_columns() columns) */
void platform_text(const char *s);
int platform_columns(void);

/* read a command after printing prompt: 0, or -1 if timeout seconds pass with
 * nothing typed (0: wait for ever) */
int platform_readline(const char *prompt, char *buf, int n, int timeout);

void platform_wait_key(void);                      /* "press a key" */
int platform_ask_yes(const char *question);         /* 1 yes, 0 no */
/* "Save as": a file name (deflt if none is typed), or "" to cancel */
void platform_ask_file(const char *question, const char *deflt, char *buf, int n);
void platform_message(const char *text);            /* a note, e.g. "Couldn't save" */

/* a room picture: in its own colours (The Hobbit's 240 x 128 in Spectrum
 * colours, Fellowship's 192 x 160 in C64 colours), and as the Mac drew it in
 * black and white (480 x 256 or 384 x 320) */
struct picture {
    int w, h;
    const uint8_t *pixels;          /* w * h colour numbers 0-15, row by row */
    const uint8_t (*rgb)[3];        /* the colours' RGB values */
    int mono_w, mono_h;
    const uint8_t *mono;            /* mono_w / 8 bytes a row, a set bit black */
};
void platform_picture(int room, const struct picture *p);

/* The Shadows of Mordor's Become menu: the characters being played, in the order
 * they first appeared (so each keeps its place), and which one the player is.
 * Choosing another types its command, as the Mac's menu did. Called when the
 * game rebuilds the menu, after each change of character. */
#define MAX_CHARACTERS 8
struct characters {
    int n, you;
    char name[MAX_CHARACTERS][24];              /* "Frodo" */
    char command[MAX_CHARACTERS][40];           /* "Become Sam"; "" for the player's */
};
void platform_characters(const struct characters *c);
#endif
