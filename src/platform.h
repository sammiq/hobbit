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

/* the game's text, a wrapped line or "\n" at a time (the game wraps at
 * platform_columns() columns) */
void platform_text(const char *s);
int platform_columns(void);

/* read a command after printing prompt: 0, or -1 if timeout seconds pass with
 * nothing typed (0: wait for ever) */
int platform_readline(const char *prompt, char *buf, int n, int timeout);

void platform_wait_key(void);                      /* "press a key" */
int platform_ask_yes(const char *question);         /* 1 yes, 0 no */
void platform_ask_file(const char *question, char *buf, int n);   /* "Save as": a file name, "" if none */
void platform_message(const char *text);            /* a note, e.g. "Couldn't save" */

/* a room picture to show: pixels, 240 x 128 Spectrum colours 0-15, row by row
 * (spectrum_rgb has their RGB values); mono, the 480 x 256 black and white
 * picture the Mac drew from it, 60 bytes a row, a set bit black */
void platform_picture(int room, const uint8_t *pixels, const uint8_t *mono);

extern const uint8_t spectrum_rgb[16][3];
#endif
