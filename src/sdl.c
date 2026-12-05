/* Mac Hobbit 1.1 port: an SDL3 front end (platform.h): one window, the room
 * picture at the top and the game's text below, with scrollback.
 *
 * Text is drawn with SDL3_ttf on a fixed grid (the game wraps its own lines at
 * platform_columns() columns), in a monospace font: fonts/LiberationMono-Regular.ttf
 * next to the program or in the current directory, a system font, or --font. With
 * no font it falls back to SDL's built-in 8x8 font.
 *
 * Options: --font file   a TrueType font (monospace)
 *          --size n      its size in points (default 16)
 *          --pictures DIR  room pictures from DIR/roomNN.png (any size), e.g. one
 *                        of the other versions' sets; may be given more than once.
 *                        F2 cycles through them, the Mac's pictures as it showed
 *                        them (black and white), and the Mac's in colour. With
 *                        no --pictures the Mac's black and white ones show first.
 *          --set n       start with the n-th of those (default 1)
 *                        A room a set has no picture for shows the Mac's. A
 *                        uniform border round a picture is cut off, and every
 *                        picture is fitted to the size the Mac's is shown at.
 *          --script file take the commands (and answers) from a file, one a line
 *          --shot f.bmp  with --script: save the window to f.bmp when the script
 *                        runs out, and stop (for testing; works with
 *                        SDL_VIDEO_DRIVER=offscreen)
 * Keys: Return enter, Backspace, Up/Down earlier commands, Page Up/Down and the
 * mouse wheel scroll back, Escape clears the line, F2 the next picture set, F3
 * light text on dark or dark on light (--dark starts with light on dark).
 *
 * The Shadows of Mordor's Become menu is a strip under the picture: the
 * characters, the player's highlighted; F5, F6... or a click on one becomes it.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include "hobbit.h"
#include "platform.h"

#define COLUMNS 76                        /* the Mac's line width */
#define MAX_LINES 2000                    /* scrollback */
#define MARGIN 16
#define PIC_W 240                         /* The Hobbit's picture, for the first layout */
#define PIC_H 128

static SDL_Window *window;
static SDL_Renderer *renderer;
static TTF_TextEngine *engine;
static TTF_Font *font;
static float cell_w = 8, cell_h = 16;      /* text grid */
static SDL_Texture *picture;               /* the room picture last shown */
static float pic_w = PIC_W, pic_h = PIC_H;  /* its size */
static int box_w = PIC_W, box_h = PIC_H;    /* the game's own picture size: every
                                               picture is fitted to its shape */

/* picture sets, in F2 order: the --pictures directories, then the Mac's own
 * pictures as the Mac showed them (black and white) and in colour */
#define MAX_SETS 10
#define MAC_COLOUR ((const char *)1)
#define MAC_MONO ((const char *)2)
static const char *sets[MAX_SETS];
static int nsets, set_now, start_set;
static int room_now = -1;                   /* the room whose picture is shown */
static struct picture mac;                  /* the Mac's picture for it */
static uint8_t mac_pixels[240 * 160];       /* (copies of its pixels) */
static uint8_t mac_mono[0x3C00];

static const char *set_name(int k)
{
    return sets[k] == MAC_COLOUR ? "Mac, colour" : sets[k] == MAC_MONO ? "Mac, black and white" : sets[k];
}
static char set_note[300];                  /* shown briefly after F2 */
static Uint64 set_note_until;

static void show_picture(void);

/* the Become menu (platform_characters) and where its names were drawn */
static struct characters chars;
static SDL_FRect char_box[MAX_CHARACTERS];

/* text colours: dark on light, or (F3) light on dark */
static SDL_Color paper = { 0xF4, 0xF0, 0xE6, 255 }, ink = { 0x20, 0x20, 0x20, 255 };

static void swap_colours(void)
{
    SDL_Color t = paper;
    paper = ink;
    ink = t;
}

/* ---- scrollback ---- */

struct line { char *s; TTF_Text *text; };
static struct line lines[MAX_LINES];
static int nlines;                         /* complete lines */
static char cur[512];                      /* the line being written */
static char input[256];                    /* what the player is typing (shown after cur) */
static int typing;                         /* the input line is shown */
static int scroll;                         /* lines scrolled back */

static void push_line(const char *s)
{
    if (nlines == MAX_LINES) {
        free(lines[0].s);
        if (lines[0].text) TTF_DestroyText(lines[0].text);
        memmove(lines, lines + 1, sizeof lines[0] * (MAX_LINES - 1));
        nlines--;
    }
    lines[nlines].s = SDL_strdup(s);
    lines[nlines].text = NULL;
    nlines++;
}

static void add_text(const char *s)
{
    for (; *s; s++) {
        if (*s == '\n') { push_line(cur); cur[0] = 0; continue; }
        size_t n = strlen(cur);
        if (n + 1 < sizeof cur) { cur[n] = *s; cur[n + 1] = 0; }
    }
    scroll = 0;
}

/* ---- drawing ---- */

static void draw_string(float x, float y, const char *s, TTF_Text **cache)
{
    if (!*s) return;
    if (!font) {                           /* SDL's 8x8 font, doubled */
        SDL_SetRenderDrawColor(renderer, ink.r, ink.g, ink.b, 255);
        SDL_SetRenderScale(renderer, 2, 2);
        SDL_RenderDebugText(renderer, x / 2, y / 2, s);
        SDL_SetRenderScale(renderer, 1, 1);
        return;
    }
    TTF_Text *t = cache ? *cache : NULL;
    if (!t) {
        t = TTF_CreateText(engine, font, s, 0);
        if (!t) return;
        if (cache) *cache = t;
    }
    TTF_SetTextColor(t, ink.r, ink.g, ink.b, ink.a);     /* F3 may have swapped them */
    TTF_DrawRendererText(t, x, y);
    if (!cache) TTF_DestroyText(t);
}

static FILE *script;
static const char *shot;

static void render_frame(void);

static void redraw(void)
{
    render_frame();
    SDL_RenderPresent(renderer);
}

/* --script: the next line of the script, or stop (saving --shot) at its end */
static void script_line(char *buf, int n)
{
    if (!fgets(buf, n, script)) {
        if (shot) {
            render_frame();
            SDL_Surface *s = SDL_RenderReadPixels(renderer, NULL);
            if (s) { SDL_SaveBMP(s, shot); SDL_DestroySurface(s); }
        }
        platform_quit();
        exit(0);
    }
    buf[strcspn(buf, "\r\n")] = 0;
}

static void render_frame(void)
{
    int w, h;
    SDL_GetRenderOutputSize(renderer, &w, &h);
    SDL_SetRenderDrawColor(renderer, paper.r, paper.g, paper.b, 255);
    SDL_RenderClear(renderer);
    float top = MARGIN;
    if (picture) {                         /* the largest whole scale that fits the width
                                              and leaves room for some text */
        /* the box the Mac's picture fills: its largest whole scale that fits the
           width and 60% of the height (so Fellowship's taller pictures show about
           as large as The Hobbit's); every picture is fitted into that box, so
           the other versions' pictures show at the same size */
        int s = (w - 2 * MARGIN) / box_w;
        while (s > 1 && box_h * s > h * 3 / 5) s--;
        float bw = s >= 1 ? (float)box_w * s : w - 2.0f * MARGIN;
        float bh = bw * box_h / box_w;
        float sc = bw / pic_w < bh / pic_h ? bw / pic_w : bh / pic_h;
        SDL_FRect r = { (w - pic_w * sc) / 2.0f, MARGIN + (bh - pic_h * sc) / 2, pic_w * sc, pic_h * sc };
        SDL_RenderTexture(renderer, picture, NULL, &r);
        top += bh + MARGIN;
    }
    if (chars.n > 1) {                     /* the Become menu: "[Frodo]  Sam (F6)" */
        float cx = (w - COLUMNS * cell_w) / 2;
        if (cx < MARGIN) cx = MARGIN;
        for (int i = 0; i < chars.n; i++) {
            char label[40];
            snprintf(label, sizeof label, i == chars.you ? "%s" : "%s (F%d)", chars.name[i], 5 + i);
            SDL_FRect r = { cx, top, (strlen(label) + 2) * cell_w, cell_h + 4 };
            char_box[i] = r;
            if (i == chars.you) {
                SDL_SetRenderDrawColor(renderer, ink.r, ink.g, ink.b, 255);
                SDL_RenderFillRect(renderer, &r);
                swap_colours();
                draw_string(r.x + cell_w, top + 2, label, NULL);
                swap_colours();
            } else {
                draw_string(r.x + cell_w, top + 2, label, NULL);
            }
            cx += r.w + cell_w;
        }
        top += cell_h + 4 + MARGIN / 2;
    }
    int rows = (int)((h - top - MARGIN) / cell_h);
    if (rows < 1) rows = 1;
    /* the visible lines: the complete ones, then the current line with the input */
    int total = nlines + 1;
    int last = total - 1 - scroll;         /* the bottom line shown */
    if (last < rows - 1) last = rows - 1 < total - 1 ? rows - 1 : total - 1;
    int first = last - rows + 1;
    if (first < 0) first = 0;
    float x = (w - COLUMNS * cell_w) / 2;
    if (x < MARGIN) x = MARGIN;
    for (int i = first; i <= last; i++) {
        float y = top + (i - first) * cell_h;
        if (i < nlines) {
            draw_string(x, y, lines[i].s, &lines[i].text);
        } else {                           /* the current line, and the cursor */
            char buf[sizeof cur + sizeof input + 2];
            snprintf(buf, sizeof buf, "%s%s", cur, typing ? input : "");
            draw_string(x, y, buf, NULL);
            if (typing && (SDL_GetTicks() / 500) % 2 == 0) {
                SDL_FRect c = { x + strlen(buf) * cell_w, y + 2, cell_w, cell_h - 4 };
                SDL_SetRenderDrawColor(renderer, ink.r, ink.g, ink.b, 255);
                SDL_RenderFillRect(renderer, &c);
            }
        }
    }
    if (set_note[0] && SDL_GetTicks() < set_note_until) {    /* which picture set, after F2 */
        float tw = strlen(set_note) * cell_w;
        SDL_FRect bg = { w - tw - 2 * MARGIN, 0, tw + 2 * MARGIN, cell_h + 8 };
        SDL_SetRenderDrawColor(renderer, paper.r, paper.g, paper.b, 255);
        SDL_RenderFillRect(renderer, &bg);
        draw_string(bg.x + MARGIN, 4, set_note, NULL);
    }
    if (scroll) {                          /* a hint that we're scrolled back */
        SDL_FRect bar = { 0, h - 4.0f, (float)w, 4 };
        SDL_SetRenderDrawColor(renderer, 0x90, 0x60, 0x30, 255);
        SDL_RenderFillRect(renderer, &bar);
    }
}

/* ---- events ---- */

enum { EV_NONE, EV_TEXT, EV_KEY };
static SDL_Keycode last_key;
static char last_text[64];

/* wait for an event for up to ms milliseconds (redrawing meanwhile); handles
 * quitting and scrolling */
static int next_event(Uint32 ms)
{
    SDL_Event e;
    redraw();
    if (!SDL_WaitEventTimeout(&e, (Sint32)ms)) return EV_NONE;
    switch (e.type) {
    case SDL_EVENT_QUIT:
        platform_quit();
        exit(0);
    case SDL_EVENT_MOUSE_WHEEL:
        scroll += e.wheel.y > 0 ? 3 : -3;
        if (scroll < 0) scroll = 0;
        if (scroll > nlines) scroll = nlines;
        return EV_NONE;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:      /* a click on a character: as its F key */
        SDL_ConvertEventToRenderCoordinates(renderer, &e);
        for (int i = 0; i < chars.n; i++) {
            SDL_FPoint pt = { e.button.x, e.button.y };
            if (SDL_PointInRectFloat(&pt, &char_box[i])) { last_key = SDLK_F5 + i; return EV_KEY; }
        }
        return EV_NONE;
    case SDL_EVENT_TEXT_INPUT:
        SDL_strlcpy(last_text, e.text.text, sizeof last_text);
        return EV_TEXT;
    case SDL_EVENT_KEY_DOWN:
        if (e.key.key == SDLK_PAGEUP) { scroll += 10; if (scroll > nlines) scroll = nlines; return EV_NONE; }
        if (e.key.key == SDLK_PAGEDOWN) { scroll -= 10; if (scroll < 0) scroll = 0; return EV_NONE; }
        if (e.key.key == SDLK_F3) { swap_colours(); return EV_NONE; }
        if (e.key.key == SDLK_F2 && nsets > 1) {
            set_now = (set_now + 1) % nsets;
            snprintf(set_note, sizeof set_note, "pictures: %s", set_name(set_now));
            set_note_until = SDL_GetTicks() + 2500;
            show_picture();
            return EV_NONE;
        }
        last_key = e.key.key;
        return EV_KEY;
    }
    return EV_NONE;
}

/* a prompt took a key: drop the text it typed, so it doesn't land in the next line */
static void drop_typed_text(void)
{
    SDL_PumpEvents();
    SDL_FlushEvent(SDL_EVENT_TEXT_INPUT);
}

/* ---- the platform ---- */

static const char *find_font(const char *given)
{
    static char path[1024];
    const char *base = SDL_GetBasePath();
    const char *names[] = {
        "fonts/LiberationMono-Regular.ttf",
        "/usr/share/fonts/liberation-mono-fonts/LiberationMono-Regular.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf",
        "/usr/share/fonts/TTF/LiberationMono-Regular.ttf",
        "/System/Library/Fonts/Menlo.ttc",
        "C:/Windows/Fonts/consola.ttf",
    };
    if (given) return given;
    if (base) {
        snprintf(path, sizeof path, "%s%s", base, names[0]);
        if (SDL_GetPathInfo(path, NULL)) return path;
    }
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++)
        if (SDL_GetPathInfo(names[i], NULL)) return names[i];
    return NULL;
}

int platform_init(int *argc, char **argv)
{
    const char *fontfile = NULL;
    float size = 16;
    int k = 1;
    for (int i = 1; i < *argc; i++) {
        if (!strcmp(argv[i], "--font") && i + 1 < *argc) fontfile = argv[++i];
        else if (!strcmp(argv[i], "--size") && i + 1 < *argc) size = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "--set") && i + 1 < *argc) start_set = atoi(argv[++i]) - 1;
        else if (!strcmp(argv[i], "--dark")) swap_colours();
        else if (!strcmp(argv[i], "--pictures") && i + 1 < *argc) {
            if (nsets < MAX_SETS - 2) sets[nsets++] = argv[i + 1];
            i++;
        }
        else if (!strcmp(argv[i], "--script") && i + 1 < *argc) script = fopen(argv[++i], "r");
        else if (!strcmp(argv[i], "--shot") && i + 1 < *argc) shot = argv[++i];
        else argv[k++] = argv[i];
    }
    *argc = k;
    sets[nsets++] = MAC_MONO;               /* the first set given is shown first */
    sets[nsets++] = MAC_COLOUR;
    if (start_set > 0 && start_set < nsets) set_now = start_set;
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 0;
    }
    if (TTF_Init()) {
        const char *f = find_font(fontfile);
        if (f) font = TTF_OpenFont(f, size);
        if (!font) fprintf(stderr, "no font (%s): using SDL's built-in one\n", f ? SDL_GetError() : "none found");
    }
    if (font) {
        int w, h;
        TTF_GetStringSize(font, "M", 0, &w, &h);
        cell_w = (float)w;
        cell_h = (float)TTF_GetFontLineSkip(font);
    } else {
        cell_w = 16; cell_h = 18;
    }
    int ww = (int)(COLUMNS * cell_w) + 2 * MARGIN;
    if (ww < 3 * PIC_W + 2 * MARGIN) ww = 3 * PIC_W + 2 * MARGIN;
    int wh = 3 * PIC_H + 2 * MARGIN + (int)(20 * cell_h) + MARGIN;
    if (!SDL_CreateWindowAndRenderer("The Hobbit", ww, wh, SDL_WINDOW_RESIZABLE, &window, &renderer)) {
        fprintf(stderr, "SDL_CreateWindowAndRenderer: %s\n", SDL_GetError());
        return 0;
    }
    SDL_SetRenderVSync(renderer, 1);
    if (font) engine = TTF_CreateRendererTextEngine(renderer);
    SDL_StartTextInput(window);
    return 1;
}

void platform_quit(void)
{
    if (picture) SDL_DestroyTexture(picture);
    for (int i = 0; i < nlines; i++) {
        if (lines[i].text) TTF_DestroyText(lines[i].text);
        free(lines[i].s);
    }
    if (engine) TTF_DestroyRendererTextEngine(engine);
    if (font) TTF_CloseFont(font);
    TTF_Quit();
    SDL_Quit();
}

int platform_columns(void) { return COLUMNS; }

void platform_text(const char *s) { add_text(s); }

void platform_message(const char *text)
{
    if (cur[0]) add_text("\n");
    add_text(text);
    add_text("\n");
}

static char history[32][256];
static int nhistory;

/* edit a line; returns 1 on Return, 0 on time-out (nothing typed) */
static int edit_line(char *buf, int n, int timeout)
{
    if (script) {
        script_line(input, sizeof input);
        SDL_strlcpy(buf, input, n);
        add_text(input);
        add_text("\n");
        input[0] = 0;
        return 1;
    }
    Uint64 start = SDL_GetTicks();
    int h = nhistory;
    typing = 1;
    for (;;) {
        int ev = next_event(250);
        if (ev == EV_TEXT) {
            for (const char *p = last_text; *p; p++) {
                size_t l = strlen(input);
                if (*p >= 32 && *p < 127 && l + 1 < sizeof input && (int)l + 1 < n) {
                    input[l] = *p; input[l + 1] = 0;
                }
            }
            scroll = 0;
        } else if (ev == EV_KEY) {
            size_t l = strlen(input);
            if (last_key == SDLK_RETURN || last_key == SDLK_KP_ENTER) break;
            if (last_key >= SDLK_F5 && last_key < SDLK_F5 + chars.n && chars.command[last_key - SDLK_F5][0]) {
                SDL_strlcpy(input, chars.command[last_key - SDLK_F5], sizeof input);   /* the menu typed it */
                break;
            }
            if (last_key == SDLK_BACKSPACE && l) input[l - 1] = 0;
            if (last_key == SDLK_ESCAPE) input[0] = 0;
            if (last_key == SDLK_UP && h > 0) SDL_strlcpy(input, history[--h % 32], sizeof input);
            if (last_key == SDLK_DOWN && h < nhistory) {
                h++;
                SDL_strlcpy(input, h < nhistory ? history[h % 32] : "", sizeof input);
            }
            scroll = 0;
        } else if (timeout > 0 && !input[0] && SDL_GetTicks() - start > (Uint64)timeout * 1000) {
            typing = 0;
            return 0;
        }
    }
    typing = 0;
    SDL_strlcpy(buf, input, n);
    if (input[0]) {
        SDL_strlcpy(history[nhistory % 32], input, sizeof history[0]);
        nhistory++;
    }
    add_text(input);                       /* echo it, as a terminal would */
    add_text("\n");
    input[0] = 0;
    return 1;
}

int platform_readline(const char *prompt, char *buf, int n, int timeout)
{
    add_text(prompt);
    if (!edit_line(buf, n, timeout)) return -1;        /* the game prints the newline */
    return 0;
}

void platform_characters(const struct characters *c) { chars = *c; }

void platform_wait_key(void)
{
    size_t l = strlen(cur);
    add_text("[press a key]");
    if (script) { char b[8]; script_line(b, sizeof b); }
    else {
        while (next_event(250) != EV_KEY) {}
        drop_typed_text();
    }
    cur[l] = 0;
}

int platform_ask_yes(const char *question)
{
    if (cur[0]) add_text("\n");
    add_text(question);
    add_text(" (Y/N) ");
    if (script) {
        char b[16];
        script_line(b, sizeof b);
        add_text(b[0] == 'y' || b[0] == 'Y' ? "Yes\n" : "No\n");
        return b[0] == 'y' || b[0] == 'Y';
    }
    for (;;) {
        int ev = next_event(250);
        if (ev == EV_KEY && (last_key == SDLK_Y || last_key == SDLK_N)) {
            drop_typed_text();
            add_text(last_key == SDLK_Y ? "Yes\n" : "No\n");
            return last_key == SDLK_Y;
        }
    }
}

void platform_ask_file(const char *question, const char *deflt, char *buf, int n)
{
    if (cur[0]) add_text("\n");
    add_text(question);
    add_text(": ");
    SDL_strlcpy(input, deflt, sizeof input);
    edit_line(buf, n, 0);
}

/* cut off a uniform border (edge rows and columns all the corner's colour), as the
 * DOS and C64 sets include the screen around the picture */
static int run_is(const Uint32 *p, int step, int n, Uint32 c)   /* n pixels all c? */
{
    for (int i = 0; i < n; i++, p += step)
        if (*p != c) return 0;
    return 1;
}

static SDL_Surface *trim(SDL_Surface *img)
{
    SDL_Surface *s = SDL_ConvertSurface(img, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(img);
    if (!s) return NULL;
    const Uint32 *px = s->pixels;
    int pitch = s->pitch / 4, x0 = 0, y0 = 0, x1 = s->w - 1, y1 = s->h - 1;
    Uint32 c = px[0];
    while (y0 < y1 && run_is(px + y0 * pitch + x0, 1, x1 - x0 + 1, c)) y0++;
    while (y1 > y0 && run_is(px + y1 * pitch + x0, 1, x1 - x0 + 1, c)) y1--;
    while (x0 < x1 && run_is(px + y0 * pitch + x0, pitch, y1 - y0 + 1, c)) x0++;
    while (x1 > x0 && run_is(px + y0 * pitch + x1, pitch, y1 - y0 + 1, c)) x1--;
    int w = x1 - x0 + 1, h = y1 - y0 + 1;
    if ((w == s->w && h == s->h) || w < s->w / 2 || h < s->h / 2)
        return s;                          /* no border, or mostly one colour: leave it */
    SDL_Surface *t = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
    if (!t) return s;
    SDL_Rect r = { x0, y0, w, h };
    SDL_BlitSurface(s, &r, t, NULL);
    SDL_DestroySurface(s);
    return t;
}

/* show room_now's picture from the current set (the Mac's if the set has none) */
static void show_picture(void)
{
    if (room_now < 0) return;
    SDL_Surface *img = NULL;
    const char *set = sets[set_now];
    if (set != MAC_COLOUR && set != MAC_MONO) {
        char path[1024];
        snprintf(path, sizeof path, "%s/room%02d.png", set, room_now);
        img = SDL_LoadPNG(path);
        if (img) img = trim(img);
    }
    if (picture) SDL_DestroyTexture(picture);
    picture = NULL;
    if (img) {
        picture = SDL_CreateTextureFromSurface(renderer, img);
        pic_w = (float)img->w; pic_h = (float)img->h;
        SDL_DestroySurface(img);
    } else if (set == MAC_MONO || !mac.pixels) {   /* a set bit black (and The Crack
                                                      of Doom's only picture) */
        static uint8_t rgb[sizeof mac_mono * 8 * 3];
        int n = mac.mono_w * mac.mono_h;
        for (int i = 0; i < n; i++)
            memset(rgb + 3 * i, mac_mono[i >> 3] & (0x80 >> (i & 7)) ? 0 : 255, 3);
        picture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STATIC, mac.mono_w, mac.mono_h);
        if (picture) SDL_UpdateTexture(picture, NULL, rgb, mac.mono_w * 3);
        pic_w = (float)mac.mono_w; pic_h = (float)mac.mono_h;
    } else {
        static uint8_t rgb[sizeof mac_pixels * 3];
        for (int i = 0; i < mac.w * mac.h; i++)
            memcpy(rgb + 3 * i, mac.rgb[mac_pixels[i] & 15], 3);
        picture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STATIC, mac.w, mac.h);
        if (picture) SDL_UpdateTexture(picture, NULL, rgb, mac.w * 3);
        pic_w = (float)mac.w; pic_h = (float)mac.h;
    }
    /* sharp pixels; at a scale that isn't whole, PIXELART keeps them even */
    if (picture) SDL_SetTextureScaleMode(picture, SDL_SCALEMODE_PIXELART);
}

void platform_picture(int room, const struct picture *p)
{
    room_now = room;
    mac = *p;
    if (p->pixels) memcpy(mac_pixels, p->pixels, (size_t)p->w * p->h);
    memcpy(mac_mono, p->mono, (size_t)p->mono_w / 8 * p->mono_h);
    box_w = p->w; box_h = p->h;
    show_picture();
}

void platform_title(const char *title)
{
    SDL_SetWindowTitle(window, title);
}
