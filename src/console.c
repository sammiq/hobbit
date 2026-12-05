/* Mac Hobbit 1.1 port: the console front end (platform.h) on stdin/stdout.
 *
 * Options: -p dir  save each room picture shown to dir (default "pictures") as
 *                  roomNN.png (its own colours) and roomNN-mac.png (as the Mac drew it)
 *          -n      don't save pictures
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <sys/select.h>
#include <sys/stat.h>
#include <unistd.h>
#else
#include <direct.h>
#endif
#include "hobbit.h"
#include "platform.h"

static const char *picdir = "pictures";
static char note[1100];                  /* printed before the next prompt */

int platform_init(int *argc, char **argv)
{
    int k = 1;
    for (int i = 1; i < *argc; i++) {
        if (!strcmp(argv[i], "-p") && i + 1 < *argc) picdir = argv[++i];
        else if (!strcmp(argv[i], "-n")) picdir = NULL;
        else argv[k++] = argv[i];
    }
    *argc = k;
    if (picdir) {
#ifdef _WIN32
        _mkdir(picdir);
#else
        mkdir(picdir, 0777);
#endif
    }
    return 1;
}

void platform_quit(void) {}

int platform_columns(void) { return 76; }

void platform_text(const char *s) { fputs(s, stdout); }

void platform_message(const char *text) { printf("%s\n", text); }

/* Shadows' Become menu: the prompt names the player's character ("Frodo> "),
 * and the characters are listed when they change */
static char you[24];

void platform_characters(const struct characters *c)
{
    static char last[MAX_CHARACTERS * 24];
    char all[MAX_CHARACTERS * 24] = "";
    for (int i = 0; i < c->n; i++) {
        if (i) strcat(all, i == c->n - 1 ? " and " : ", ");
        strcat(all, c->name[i]);
    }
    snprintf(you, sizeof you, "%s", c->n ? c->name[c->you] : "");
    if (c->n > 1 && strcmp(all, last))
        printf("(Characters: %s. \"become\" and a name switches between them.)\n", all);
    strcpy(last, all);
}

int platform_readline(const char *prompt, char *buf, int n, int timeout)
{
    if (note[0]) { fputs(note, stdout); note[0] = 0; }
    if (you[0] && !strcmp(prompt, "> ")) fputs(you, stdout);
    fputs(prompt, stdout);
    fflush(stdout);
#ifndef _WIN32
    if (timeout > 0) {
        fd_set fds;
        struct timeval tv = { timeout, 0 };
        FD_ZERO(&fds);
        FD_SET(0, &fds);
        if (select(1, &fds, NULL, NULL, &tv) == 0) return -1;   /* the game prints the newline */
    }
#endif
    if (!fgets(buf, n, stdin)) {
        fputs("\n", stdout);
        exit(0);
    }
    buf[strcspn(buf, "\r\n")] = 0;
    return 0;
}

int platform_ask_yes(const char *question)
{
    char line[64];
    for (;;) {
        printf("%s (y/n) ", question);
        fflush(stdout);
        if (!fgets(line, sizeof line, stdin)) return 0;
        if (line[0] == 'y' || line[0] == 'Y') return 1;
        if (line[0] == 'n' || line[0] == 'N') return 0;
    }
}

void platform_ask_file(const char *question, const char *deflt, char *buf, int n)
{
    printf("%s (%s): ", question, deflt);
    fflush(stdout);
    if (!fgets(buf, n, stdin)) buf[0] = 0;
    buf[strcspn(buf, "\r\n")] = 0;
    if (!buf[0]) snprintf(buf, n, "%s", deflt);
}

void platform_wait_key(void)
{
    char line[64];
    fputs("[press Return]", stdout);
    fflush(stdout);
    if (!fgets(line, sizeof line, stdin)) exit(0);
}

void platform_title(const char *title) { (void)title; }

void platform_picture(int room, const struct picture *p)
{
    if (!picdir) return;
    picture_save(picdir, room);
    snprintf(note, sizeof note, "[picture: %s/room%02d%s.png]\n", picdir, room,
             p->pixels ? "" : "-mac");       /* (The Crack of Doom's has no colour version) */
}
