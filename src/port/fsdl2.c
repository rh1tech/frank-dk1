/*
 * frank-dk1 — the SDL2 subset KeeperFX's kept sources call (src/compat/
 * SDL2/SDL.h), on frank-sdk.
 *
 * Video: one window, whose surface is 8-bit at the mode's size, so the
 * engine draws straight into it (bflib_video.c then needs no second
 * surface and no blit). A 320-wide frame is drawn in SRAM and copied on
 * SDL_UpdateWindowSurface to the frame core 1 shows (64 KB, about 50 us),
 * so a frame is never seen half drawn; a 640-wide one (the frontend) is
 * drawn in PSRAM and copied on each update into the halves core 1 shows:
 * its even rows into SRAM, its odd rows into PSRAM (kv_set_source_split:
 * the PSRAM is too busy for all of a frame's rows). Other surfaces are
 * plain memory.
 *
 * Events: frank_input's USB keyboard and mouse, as SDL events (key codes
 * are HID usage codes, see SDL.h).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hardware/xip_cache.h"
#include "kfx_gpoly.h"
#include "kfx_progress.h"
#include "kfx_cfg.h"
#include "kfx_ui.h"

#include <SDL2/SDL.h>

#include "frank/input.h"
#include "frank/platform.h"
#include "kfx_sprcache.h"
#include "kfx_video.h"
#include "pico/stdlib.h"

/* ---- surfaces ---- */
typedef struct {
    SDL_Surface s;
    SDL_PixelFormat fmt;
    SDL_Palette pal;
    SDL_Color colors[256];
} surface_t;

static SDL_Surface *surface_new(int w, int h, int depth, void *pixels)
{
    surface_t *t = calloc(1, sizeof(*t));
    if (!t)
        return NULL;
    t->pal.ncolors = 256;
    t->pal.colors = t->colors;
    t->fmt.palette = depth == 8 ? &t->pal : NULL;
    t->fmt.BitsPerPixel = (Uint8)depth;
    t->fmt.BytesPerPixel = (Uint8)((depth + 7) / 8);
    t->s.format = &t->fmt;
    t->s.w = w;
    t->s.h = h;
    t->s.pitch = w * t->fmt.BytesPerPixel;
    t->s.pixels = pixels;
    return &t->s;
}

SDL_Surface *SDL_CreateRGBSurface(Uint32 flags, int w, int h, int depth, Uint32 rm, Uint32 gm, Uint32 bm, Uint32 am)
{
    (void)flags; (void)rm; (void)gm; (void)bm; (void)am;
    if (depth != 8) {
        printf("fsdl2: no %d-bit surfaces\n", depth);
        return NULL;
    }
    void *px = calloc(1, (size_t)w * (size_t)h);
    if (!px)
        return NULL;
    SDL_Surface *s = surface_new(w, h, depth, px);
    if (!s)
        free(px);
    return s;
}

void SDL_FreeSurface(SDL_Surface *s)
{
    if (!s || (s->flags & SDL_HWSURFACE)) /* the window's: kept */
        return;
    free(s->pixels);
    free(s);
}

int SDL_LockSurface(SDL_Surface *s) { s->locked++; return 0; }
void SDL_UnlockSurface(SDL_Surface *s) { if (s->locked) s->locked--; }
int SDL_SetColorKey(SDL_Surface *s, int flag, Uint32 key) { (void)s; (void)flag; (void)key; return 0; }

void kfx_input_tick(void);
int SDL_BlitSurface(SDL_Surface *src, const SDL_Rect *srcrect, SDL_Surface *dst, SDL_Rect *dstrect)
{
    SDL_Rect sr = srcrect ? *srcrect : (SDL_Rect){0, 0, src->w, src->h};
    int dx = dstrect ? dstrect->x : 0, dy = dstrect ? dstrect->y : 0;
    if (sr.x < 0) { dx -= sr.x; sr.w += sr.x; sr.x = 0; }
    if (sr.y < 0) { dy -= sr.y; sr.h += sr.y; sr.y = 0; }
    if (dx < 0) { sr.x -= dx; sr.w += dx; dx = 0; }
    if (dy < 0) { sr.y -= dy; sr.h += dy; dy = 0; }
    if (sr.x + sr.w > src->w) sr.w = src->w - sr.x;
    if (sr.y + sr.h > src->h) sr.h = src->h - sr.y;
    if (dx + sr.w > dst->w) sr.w = dst->w - dx;
    if (dy + sr.h > dst->h) sr.h = dst->h - dy;
    if (sr.w <= 0 || sr.h <= 0)
        return 0;
    const uint8_t *s = (const uint8_t *)src->pixels + sr.y * src->pitch + sr.x;
    uint8_t *d = (uint8_t *)dst->pixels + dy * dst->pitch + dx;
    for (int y = 0; y < sr.h; y++, s += src->pitch, d += dst->pitch) {
        memcpy(d, s, (size_t)sr.w);
        if (!(y & 15))
            kfx_input_tick();
    }
    return 0;
}

int SDL_FillRect(SDL_Surface *dst, const SDL_Rect *rect, Uint32 color)
{
    SDL_Rect r = rect ? *rect : (SDL_Rect){0, 0, dst->w, dst->h};
    if (r.x < 0) { r.w += r.x; r.x = 0; }
    if (r.y < 0) { r.h += r.y; r.y = 0; }
    if (r.x + r.w > dst->w) r.w = dst->w - r.x;
    if (r.y + r.h > dst->h) r.h = dst->h - r.y;
    uint8_t *d = (uint8_t *)dst->pixels + r.y * dst->pitch + r.x;
    for (int y = 0; y < r.h; y++, d += dst->pitch)
        memset(d, (int)color, (size_t)r.w);
    return 0;
}

/* the pointer, as SDL would report it (the window's middle at first) */
static int mouse_x, mouse_y;
/* the mouse's speed, in percent of its counts (kfx_cfg.c) */
int kfx_mouse_speed = 50;
/* the mouse's up and down as frank-sdk gives them (0: turned back, the pointer follows the hand) */
int kfx_mouse_invert;
/* F12, or a pad's Home: the menu at the next frame shown (kfx_ui.c) */
static volatile bool menu_req;
/* the engine's pointer (bflib_mouse.cpp) */
int LbMouseSetPosition(long x, long y);
void kfx_input_tick(void);
static void queue_drop_motion(void);

/* ---- the window ---- */
struct SDL_Window {
    int w, h;
    Uint32 flags;
    SDL_Surface *surface;
};

static SDL_Window window;
/* The game's 320-wide frames, in SRAM: drawn in one, shown from the other;
 * or the menus' even rows. The second half is the progress screen's too
 * (kfx_progress.c). */
static uint8_t vbuf[640 * 240] __attribute__((aligned(4)));
#define frame_draw (vbuf)
#define frame_show (vbuf + FRAME_320)     /* right after the drawn one: */
#define FRAME_FREE (vbuf + 2 * FRAME_320) /* the rest holds the view's tiles (kfx_gpoly.c) */
#define frame_overlay (vbuf + 320 * 240)
#define FRAME_320 (320 * 200)
static uint8_t *frame_big; /* 640x480, in PSRAM: the menus draw here */
static uint8_t *frame_odd; /* 640x240, in PSRAM: their odd rows shown from here */
/* each odd row's hash as last written there: only rows that changed are
 * written again (the PSRAM's time is the picture's too) */
static uint32_t odd_hash[240];
static bool odd_hash_ok;
static int tiles_out;      /* the tiles may use FRAME_FREE after so many frames; 0: they do */

/* The PSRAM half core 1 shows is read past the XIP cache (kfx_video.c): its
 * lines leave the cache once, and it is written through the uncached alias. */
static void psram_uncache(uint8_t *p, size_t n)
{
    xip_cache_clean_range((uintptr_t)p - XIP_BASE, n);
    xip_cache_invalidate_range((uintptr_t)p - XIP_BASE, n);
}

uint8_t *kfx_overlay_frame(void)
{
    kfx_gpoly_cache_mem(NULL, 0); /* (its rows are there) */
    tiles_out = 3;
    return frame_overlay;
}
uint8_t *kfx_vbuf(void) { return vbuf; } /* kfx_ui_hal.c: the even rows of its screen */

/* The menus' frame: a rectangle filled where it is drawn and where it is
 * shown (both halves), at once (kfx_progress.c's bar on the loading screen);
 * false in the game's mode */
bool kfx_menu_fill(int x, int y, int w, int h, uint8_t c)
{
    if (!frame_big || window.w != 640)
        return false;
    uint8_t *odd = frame_odd ? kv_uncached(frame_odd) : NULL;
    for (int r = y; r < y + h && r < window.h; r++) {
        memset(frame_big + r * 640 + x, c, (size_t)w);
        if (!(r & 1))
            memset(vbuf + (r >> 1) * 640 + x, c, (size_t)w);
        else if (odd)
            memset(odd + (r >> 1) * 640 + x, c, (size_t)w);
    }
    odd_hash_ok = false;
    return true;
}

/* the colour of the menus' palette nearest to R G B */
int kfx_menu_colour(int r, int g, int b)
{
    if (!window.surface || !window.surface->format->palette)
        return 0;
    const SDL_Color *c = window.surface->format->palette->colors;
    int best = 0, bd = 1 << 30;
    for (int i = 0; i < 256; i++) {
        int d = (c[i].r - r) * (c[i].r - r) + (c[i].g - g) * (c[i].g - g) + (c[i].b - b) * (c[i].b - b);
        if (d < bd) {
            bd = d;
            best = i;
        }
    }
    return best;
}
int kfx_game_mode;

int SDL_Init(Uint32 flags) { (void)flags; return 0; }
void SDL_Quit(void) {}
const char *SDL_GetError(void) { return "fsdl2"; }

SDL_Window *SDL_CreateWindow(const char *title, int x, int y, int w, int h, Uint32 flags)
{
    (void)title; (void)x; (void)y;
    if (!((w == 320 && h <= 200) || (w == 640 && h <= 480))) {
        printf("fsdl2: no %dx%d mode (320x200, 640x400/480)\n", w, h);
        return NULL;
    }
    window.flags = flags;
    SDL_SetWindowSize(&window, w, h);
    return window.surface ? &window : NULL;
}

void SDL_SetWindowSize(SDL_Window *win, int w, int h)
{
    if (win->surface && win->w == w && win->h == h)
        return;
    kfx_ui_handover(); /* the loading page goes */
    uint8_t *px;
    if (w == 320) {
        kfx_game_mode = 1; /* kfx_heapwatch.c: the first failure in the game */
        /* the menus' frame is not needed in the game */
        kv_set_source(NULL, 0, 0);
        kv_wait_vsync();
        free(frame_odd);
        frame_odd = NULL;
        free(frame_big);
        frame_big = NULL;
        px = frame_draw;
        memset(vbuf, 0, sizeof(vbuf));
        tiles_out = 1;
        kv_set_source(frame_show, w, h);
    } else {
        kfx_gpoly_cache_mem(NULL, 0);
        if (!frame_big)
            frame_big = frank_psram_malloc(640 * 480);
        if (!frame_big)
            return;
        if (!frame_odd) {
            frame_odd = frank_psram_malloc(640 * 240);
            if (frame_odd)
                psram_uncache(frame_odd, 640 * 240);
        }
        memset(frame_big, 0, 640 * 480);
        memset(vbuf, 0, sizeof(vbuf));
        if (frame_odd)
            memset(kv_uncached(frame_odd), 0, 640 * 240);
        odd_hash_ok = false;
        px = frame_big;
        /* without the odd half: the even rows doubled */
        kv_set_source_split(vbuf, frame_odd, h);
    }
    if (!win->surface)
        win->surface = surface_new(w, h, 8, px);
    if (!win->surface)
        return;
    win->surface->flags = SDL_HWSURFACE;
    win->surface->w = w;
    win->surface->h = h;
    win->surface->pitch = w;
    win->surface->pixels = px;
    win->w = w;
    win->h = h;
    /* the pointer in the middle: at a corner (no mouse yet) the game scrolls
     * its view to the map's edge */
    mouse_x = w / 2;
    mouse_y = h / 2;
}

SDL_Surface *SDL_GetWindowSurface(SDL_Window *win) { return win->surface; }

/* pictures a second, at the top right of the dungeon's */
static void draw_fps(uint8_t *f)
{
    static const uint16_t digit[10] = {075557, 022222, 071747, 071717, 055711, 074717, 074757, 071111, 075757, 075717};
    static uint32_t t0;
    static int n, fps;
    const uint32_t now = time_us_32();
    n++;
    if (now - t0 >= 500000u) {
        fps = (int)(((uint64_t)n * 1000000u + (now - t0) / 2) / (now - t0));
        n = 0;
        t0 = now;
    }
    const uint8_t ink = (uint8_t)kfx_menu_colour(255, 255, 255), back = (uint8_t)kfx_menu_colour(0, 0, 0);
    for (int y = 0; y < 9; y++)
        memset(f + (y + 2) * 320 + 300, back, 18);
    for (int k = 0, v = fps; k < 2; k++, v /= 10)
        for (int y = 0; y < 5; y++)
            for (int x = 0; x < 3; x++)
                if (digit[v % 10] >> (14 - y * 3 - x) & 1)
                    f[(y + 4) * 320 + 311 - k * 5 + x] = ink;
}

/* the frame drawn to where core 1 shows it from */
static void present(SDL_Window *win)
{
    if (win->w == 320) {
        /* Copied while the beam is above or below the picture, so that a
         * frame is never shown in parts: at 60 frames a second if they are
         * ready in time. One that took longer goes out at once. */
        static uint32_t shown_at;
        while (kv_frame_count() == shown_at)
            kfx_input_tick();
        shown_at = kv_frame_count();
        memcpy(frame_show, frame_draw, (size_t)win->w * (size_t)win->h);
        if (kfx_cfg.show_fps)
            draw_fps(frame_show);
        if (tiles_out && !kv_overlay_shown() && --tiles_out == 0)
            kfx_gpoly_cache_mem(FRAME_FREE, sizeof(vbuf) - 2 * FRAME_320);
    } else if (frame_big) {
        uint8_t *odd = frame_odd ? kv_uncached(frame_odd) : NULL;
        for (int y = 0; y < win->h / 2; y++) {
            kfx_input_tick();
            memcpy(vbuf + y * 640, frame_big + 2 * y * 640, 640);
            if (!odd)
                continue;
            const uint32_t *src = (const uint32_t *)(frame_big + (2 * y + 1) * 640);
            uint32_t h = 2166136261u;
            for (int i = 0; i < 640 / 4; i++)
                h = (h ^ src[i]) * 16777619u;
            if (odd_hash_ok && odd_hash[y] == h)
                continue;
            odd_hash[y] = h;
            memcpy(odd + y * 640, src, 640);
        }
        odd_hash_ok = odd != NULL;
    }
}

/* The firmware's menu over this frame; the game waits. Its screen takes
 * vbuf and kfx_pool: the game's frame is put back from where it was kept. */
static void menu(SDL_Window *win)
{
    static uint8_t rgb[256][3] __attribute__((section(".psram_bss")));
    const SDL_Color *c = win->surface->format->palette->colors;
    for (int i = 0; i < 256; i++) {
        rgb[i][0] = c[i].r;
        rgb[i][1] = c[i].g;
        rgb[i][2] = c[i].b;
    }
    const bool small = win->w == 320;
    uint8_t *shot = small ? kfx_pool + KFX_UI_SHOT : frame_big;
    if (small) {
        kfx_gpoly_cache_mem(NULL, 0); /* the tiles in vbuf */
        memcpy(shot, frame_draw, FRAME_320);
    }
    printf("menu: open\n");
    kfx_ui_ingame(shot, win->w, win->h, (const uint8_t(*)[3])rgb);
    if (small) {
        kv_set_source(NULL, 0, 0);
        kv_wait_vsync();
        kv_wait_vsync();
        memset(vbuf, 0, sizeof(vbuf));
        memcpy(frame_draw, shot, FRAME_320);
        memcpy(frame_show, shot, FRAME_320);
        extern int parchment_loaded; /* gui_parchment.c: the map's picture is in poly_pool */
        parchment_loaded = 0;
        tiles_out = 1;
        kv_set_source(frame_show, win->w, win->h);
    } else {
        odd_hash_ok = false;
        present(win);
        kv_set_source_split(vbuf, frame_odd, win->h);
    }
    kv_set_palette(&c[0].r, sizeof(SDL_Color));
    kfx_ui_swallow();
    printf("menu: closed\n");
}

static bool pointer_in_frame;
void kfx_pointer_in_frame(void) { pointer_in_frame = true; }

int SDL_UpdateWindowSurface(SDL_Window *win)
{
    const bool pointer = pointer_in_frame;
    pointer_in_frame = false;
    kfx_render_frame++;
    if (kfx_progress_flip()) {
        /* the level's first frame: what the mouse did while it loaded is
         * forgotten (it came as one jump, to the edge, and the view
         * scrolled), the pointer in the middle */
        {
            int ddx, ddy, dw;
            uint8_t db;
            frank_input_poll();
            (void)frank_input_mouse(&ddx, &ddy, &dw, &db);
            queue_drop_motion();
            mouse_x = win->w / 2;
            mouse_y = win->h / 2;
            LbMouseSetPosition(mouse_x, mouse_y);
        }
        /* the progress screen off: it was drawn where the frame is shown
         * from, so this frame first shows from where it was drawn (the
         * engine waits here meanwhile), then from its usual place */
        if (win->w == 320) {
            kv_set_source(frame_draw, win->w, win->h);
            kv_show_overlay(NULL, NULL, 0);
            kv_wait_vsync();
            memcpy(frame_show, frame_draw, (size_t)win->w * (size_t)win->h);
            kv_set_source(frame_show, win->w, win->h);
            kv_wait_vsync();
            return 0;
        }
        kv_show_overlay(NULL, NULL, 0);
        kv_wait_vsync();
        odd_hash_ok = false;
    }
    if (menu_req) {
        menu_req = false;
        menu(win);
    }
    present(win);
    kv_cursor_show(pointer);
    return 0;
}

int SDL_SetPaletteColors(SDL_Palette *pal, const SDL_Color *colors, int first, int n)
{
    if (first < 0 || first + n > 256)
        return -1;
    memcpy(pal->colors + first, colors, (size_t)n * sizeof(SDL_Color));
    if (window.surface && pal == window.surface->format->palette)
        kv_set_palette(&pal->colors[0].r, sizeof(SDL_Color));
    return 0;
}

Uint32 SDL_GetWindowFlags(SDL_Window *win) { return win->flags; }
int SDL_GetWindowDisplayIndex(SDL_Window *win) { (void)win; return 0; }
int SDL_SetWindowDisplayMode(SDL_Window *win, const SDL_DisplayMode *mode) { (void)win; (void)mode; return 0; }
int SDL_SetWindowFullscreen(SDL_Window *win, Uint32 flags) { win->flags = flags; return 0; }
void SDL_SetWindowPosition(SDL_Window *win, int x, int y) { (void)win; (void)x; (void)y; }
void SDL_SetWindowBordered(SDL_Window *win, SDL_bool bordered) { (void)win; (void)bordered; }
int SDL_GetNumVideoDisplays(void) { return 1; }

int SDL_GetDisplayBounds(int display, SDL_Rect *rect)
{
    (void)display;
    *rect = (SDL_Rect){0, 0, KV_OUT_W, KV_OUT_H};
    return 0;
}

int SDL_GetDesktopDisplayMode(int display, SDL_DisplayMode *mode)
{
    (void)display;
    *mode = (SDL_DisplayMode){0, KV_OUT_W, KV_OUT_H, 60, NULL};
    return 0;
}

int SDL_GetCurrentDisplayMode(int display, SDL_DisplayMode *mode) { return SDL_GetDesktopDisplayMode(display, mode); }

SDL_DisplayMode *SDL_GetClosestDisplayMode(int display, const SDL_DisplayMode *mode, SDL_DisplayMode *closest)
{
    (void)display;
    if (mode->w > KV_OUT_W || mode->h > KV_OUT_H)
        return NULL;
    *closest = *mode;
    closest->refresh_rate = 60;
    return closest;
}

/* ---- time ---- */
Uint32 SDL_GetTicks(void) { return (Uint32)(time_us_64() / 1000); }

void SDL_Delay(Uint32 ms)
{
    uint64_t end = time_us_64() + (uint64_t)ms * 1000;
    while (time_us_64() < end) {
        frank_watchdog_feed();
        frank_console_poll(NULL, NULL);
        frank_input_poll();
        tight_loop_contents();
    }
}

/* ---- message boxes: on the console ---- */
int SDL_ShowSimpleMessageBox(Uint32 flags, const char *title, const char *message, SDL_Window *win)
{
    (void)flags; (void)win;
    printf("[%s] %s\n", title ? title : "", message ? message : "");
    return 0;
}

int SDL_ShowMessageBox(const SDL_MessageBoxData *data, int *buttonid)
{
    printf("[%s] %s\n", data->title ? data->title : "", data->message ? data->message : "");
    /* the default answer: the button Return would press */
    *buttonid = data->numbuttons ? data->buttons[0].buttonid : -1;
    for (int i = 0; i < data->numbuttons; i++)
        if (data->buttons[i].flags & SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT)
            *buttonid = data->buttons[i].buttonid;
    return 0;
}

/* ---- the mouse: relative motion, the engine draws its own pointer ---- */
static uint8_t mouse_buttons;

Uint32 SDL_GetMouseState(int *x, int *y)
{
    if (x) *x = mouse_x;
    if (y) *y = mouse_y;
    return (mouse_buttons & 1 ? 1u : 0) | (mouse_buttons & 4 ? 2u : 0) | (mouse_buttons & 2 ? 4u : 0);
}

void SDL_WarpMouseInWindow(SDL_Window *win, int x, int y) { (void)win; mouse_x = x; mouse_y = y; }
SDL_Window *SDL_GetMouseFocus(void) { return &window; }
SDL_Window *SDL_GetKeyboardFocus(void) { return &window; }
int SDL_SetRelativeMouseMode(SDL_bool on) { (void)on; return 0; }
int SDL_ShowCursor(int toggle) { (void)toggle; return 0; }

/* ---- events ---- */
#define EVQ 64
static SDL_Event evq[EVQ];
static unsigned evq_head, evq_tail;
static bool focus_sent;

static void push(const SDL_Event *ev)
{
    if (evq_tail - evq_head < EVQ)
        evq[evq_tail++ % EVQ] = *ev;
}

/* The pointer as it is shown (kfx_video.c, over the picture at scan-out):
 * where the engine has it (base), and what the mouse has moved since
 * (moved: the motion events still in the queue). */
static int base_x, base_y, moved_x, moved_y, hot_x, hot_y;
static void pointer_show(void)
{
    int x = base_x + moved_x, y = base_y + moved_y;
    x = x < 0 ? 0 : x >= window.w ? window.w - 1 : x;
    y = y < 0 ? 0 : y >= window.h ? window.h - 1 : y;
    kv_cursor_move(x - hot_x, y - hot_y);
}

/* the engine's pointer moved, or has another hot spot (bflib_mspointer.cpp) */
void kfx_pointer_at(int x, int y, int hx, int hy)
{
    base_x = x;
    base_y = y;
    hot_x = hx;
    hot_y = hy;
    pointer_show();
}

/* the bench: a mouse moved to the right, a count each ms (kfx_harness.c) */
static uint32_t glide_ms, glide_t;
void kfx_inject_glide(uint32_t ms)
{
    glide_t = time_us_32();
    glide_ms = ms;
}

/* The mouse, into the event queue */
static void mouse_events(void)
{
    SDL_Event ev;
    int dx, dy, wheel;
    uint8_t buttons;
    bool any = frank_input_mouse(&dx, &dy, &wheel, &buttons);
    if (glide_ms) { /* the bench's hand */
        const uint32_t now = time_us_32(), ms = (now - glide_t) / 1000u;
        if (ms) {
            dx += (int)ms;
            glide_t += ms * 1000u;
            glide_ms = ms >= glide_ms ? 0 : glide_ms - ms;
            any = true;
        }
    }
    if (any) {
        /* frank-sdk turns the USB mouse's up and down over (for games that
         * steer with it): back, so the pointer follows the hand (as
         * frank-diablo's "mouseinvert", on by default) */
        if (!kfx_mouse_invert)
            dy = -dy;
        static bool entered;
        if (!entered) { /* a mouse: in the window from now on */
            memset(&ev, 0, sizeof(ev));
            ev.window.type = SDL_WINDOWEVENT;
            ev.window.event = SDL_WINDOWEVENT_ENTER;
            push(&ev);
            entered = true;
        }
        {
            /* the speed, the fractions kept (frank-diablo's way) */
            static int rx, ry;
            rx += dx * kfx_mouse_speed;
            ry += dy * kfx_mouse_speed;
            dx = rx / 100;
            dy = ry / 100;
            rx -= dx * 100;
            ry -= dy * 100;
        }
        if (dx || dy) {
            mouse_x += dx;
            mouse_y += dy;
            /* kept on the screen */
            if (mouse_x < 0) mouse_x = 0;
            if (mouse_y < 0) mouse_y = 0;
            if (mouse_x >= window.w) mouse_x = window.w - 1;
            if (mouse_y >= window.h) mouse_y = window.h - 1;
            moved_x += dx;
            moved_y += dy;
            memset(&ev, 0, sizeof(ev));
            ev.motion.type = SDL_MOUSEMOTION;
            ev.motion.x = mouse_x;
            ev.motion.y = mouse_y;
            ev.motion.xrel = dx;
            ev.motion.yrel = dy;
            SDL_Event *last = &evq[(evq_tail - 1) % EVQ];
            if (evq_tail != evq_head && last->type == SDL_MOUSEMOTION) { /* one with the last */
                last->motion.x = mouse_x;
                last->motion.y = mouse_y;
                last->motion.xrel += dx;
                last->motion.yrel += dy;
            } else if (evq_tail - evq_head < EVQ) {
                push(&ev);
            } else {
                moved_x -= dx;
                moved_y -= dy;
            }
            pointer_show();
        }
        /* frank_input: bit 0 left, 1 right, 2 middle */
        static const uint8_t sdl_button[3] = {SDL_BUTTON_LEFT, SDL_BUTTON_RIGHT, SDL_BUTTON_MIDDLE};
        uint8_t changed = buttons ^ mouse_buttons;
        for (int b = 0; b < 3; b++) {
            if (!(changed & (1u << b)))
                continue;
            memset(&ev, 0, sizeof(ev));
            ev.button.type = (buttons & (1u << b)) ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
            ev.button.button = sdl_button[b];
            ev.button.state = (buttons >> b) & 1;
            ev.button.x = mouse_x;
            ev.button.y = mouse_y;
            push(&ev);
        }
        mouse_buttons = buttons;
        if (wheel) {
            memset(&ev, 0, sizeof(ev));
            ev.wheel.type = SDL_MOUSEWHEEL;
            ev.wheel.y = wheel;
            push(&ev);
        }
    }
}

/* The mouse read between the frame's parts, 2 ms apart at most: its reports
 * come one for each request, and one is requested when the last was taken.
 * Read once a frame, each was a frame old, and the pointer trailed the hand
 * (the menus: 14 frames a second). Not while the queue is read, nor from
 * within itself. */
static uint32_t tick_last, tick_gap;
void kfx_input_tick(void)
{
    static bool busy;
    const uint32_t now = time_us_32();
    if (busy || now - tick_last < 2000)
        return;
    busy = true;
    if (now - tick_last > tick_gap)
        tick_gap = now - tick_last;
    tick_last = now;
    frank_input_poll();
    mouse_events();
    busy = false;
}

/* the longest the mouse went unread since the last call, in us (~C stat~) */
uint32_t kfx_input_gap(void)
{
    const uint32_t g = tick_gap;
    tick_gap = 0;
    return g;
}

static void queue_drop_motion(void)
{
    for (unsigned i = evq_head; i != evq_tail; i++)
        if (evq[i % EVQ].type == SDL_MOUSEMOTION)
            evq[i % EVQ].motion.xrel = evq[i % EVQ].motion.yrel = 0;
    moved_x = moved_y = 0;
}

/* The motion still in the queue given to the engine now: for what it draws
 * at the pointer (the hand and what it holds), late in the frame. */
void kfx_pointer_sync(void)
{
    kfx_input_tick();
    const int x = moved_x, y = moved_y;
    if (!x && !y)
        return;
    queue_drop_motion();
    LbMouseSetPosition(base_x + x, base_y + y);
}

/* the console too: ~BOOT~ and ~C ...~ reach the board while the game runs
 * (its loop polls the events every frame), and the watchdog is fed */
static void gather(void)
{
    frank_console_poll(NULL, NULL);
    frank_watchdog_feed();
    frank_crumb_tick();
    extern void kfx_watch_poll(void);
    kfx_watch_poll();
    extern void kfx_music_poll(void);
    kfx_music_poll(); /* the music's ring topped up from the card */
    frank_prof_dump_if_done(); /* "~C prof US~": the samples, when taken */
    frank_input_poll();
    tick_last = time_us_32();
    kfx_cfg_dvi_check(); /* DEL at power-on: the sound off HDMI */
    static uint32_t pads_was;
    const uint32_t pads = kfx_ui_pads();
    if (pads & ~pads_was & FRANK_PAD_HOME)
        menu_req = true;
    pads_was = pads;
    SDL_Event ev;
    if (!focus_sent) {
        /* the window has the focus from the start; the mouse is "outside"
         * until one moves: with none, the game pans its view at the edge
         * the pointer was left at (front_input.c) */
        memset(&ev, 0, sizeof(ev));
        ev.window.type = SDL_WINDOWEVENT;
        ev.window.event = SDL_WINDOWEVENT_FOCUS_GAINED;
        push(&ev);
        ev.window.event = SDL_WINDOWEVENT_LEAVE;
        push(&ev);
        focus_sent = true;
    }
    frank_key_t k;
    while (frank_input_key(&k)) {
        if (k.key == 0x45) { /* F12: the firmware's menu, not the game's key */
            if (k.down)
                menu_req = true;
            continue;
        }
        memset(&ev, 0, sizeof(ev));
        ev.key.type = k.down ? SDL_KEYDOWN : SDL_KEYUP;
        ev.key.state = k.down;
        ev.key.keysym.scancode = k.key;
        ev.key.keysym.sym = k.key;
        ev.key.keysym.mod = k.modifiers;
        push(&ev);
    }
    mouse_events();
}

/* ---- the test harness's input (kfx_harness.c): into the same queue ---- */
static uint8_t inj_mods;
static struct {
    int sym;
    uint32_t at_us;
} inj_release[8];

static void inj_enter(void)
{
    static bool entered;
    if (entered)
        return;
    SDL_Event ev;
    memset(&ev, 0, sizeof(ev));
    ev.window.type = SDL_WINDOWEVENT;
    ev.window.event = SDL_WINDOWEVENT_ENTER;
    push(&ev);
    entered = true;
}

/* a key pressed by the test harness since the last look (kfx_movie.cpp: a
 * film stops on it, as on a real key) */
volatile bool kfx_injected_key;

void kfx_inject_key(int sym, bool down)
{
    static const uint8_t mod_bit[8] = {KMOD_LCTRL, KMOD_LSHIFT, KMOD_LALT, 0, KMOD_RCTRL, KMOD_RSHIFT, KMOD_RALT, 0};
    if (down)
        kfx_injected_key = true;
    if (sym >= SDLK_LCTRL && sym <= SDLK_RGUI) {
        if (down)
            inj_mods |= mod_bit[sym - SDLK_LCTRL];
        else
            inj_mods &= (uint8_t)~mod_bit[sym - SDLK_LCTRL];
    }
    SDL_Event ev;
    memset(&ev, 0, sizeof(ev));
    ev.key.type = down ? SDL_KEYDOWN : SDL_KEYUP;
    ev.key.state = down;
    ev.key.keysym.scancode = sym;
    ev.key.keysym.sym = sym;
    ev.key.keysym.mod = inj_mods;
    push(&ev);
}

/* pressed now, released after ms (from the event poll) */
void kfx_inject_key_for(int sym, uint32_t ms)
{
    kfx_inject_key(sym, true);
    for (int i = 0; i < 8; i++)
        if (!inj_release[i].sym) {
            inj_release[i].sym = sym;
            inj_release[i].at_us = time_us_32() + ms * 1000u;
            return;
        }
    kfx_inject_key(sym, false);
}

/* button: SDL_BUTTON_LEFT/RIGHT/MIDDLE */
void kfx_inject_button(int button, bool down)
{
    inj_enter();
    SDL_Event ev;
    memset(&ev, 0, sizeof(ev));
    ev.button.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
    ev.button.button = (Uint8)button;
    ev.button.state = down;
    ev.button.x = mouse_x;
    ev.button.y = mouse_y;
    push(&ev);
}

void kfx_inject_wheel(int y)
{
    inj_enter();
    SDL_Event ev;
    memset(&ev, 0, sizeof(ev));
    ev.wheel.type = SDL_MOUSEWHEEL;
    ev.wheel.y = y;
    push(&ev);
}

/* the mouse "in the window" (the game ignores clicks until it is) */
void kfx_inject_mouse_on(void) { inj_enter(); }

static void inj_releases(void)
{
    uint32_t now = time_us_32();
    for (int i = 0; i < 8; i++)
        if (inj_release[i].sym && (int32_t)(now - inj_release[i].at_us) >= 0) {
            kfx_inject_key(inj_release[i].sym, false);
            inj_release[i].sym = 0;
        }
}

int SDL_PollEvent(SDL_Event *ev)
{
    inj_releases();
    if (evq_head == evq_tail)
        gather();
    if (evq_head == evq_tail)
        return 0;
    if (evq[evq_head % EVQ].type == SDL_MOUSEMOTION) {
        moved_x -= evq[evq_head % EVQ].motion.xrel;
        moved_y -= evq[evq_head % EVQ].motion.yrel;
    }
    if (ev)
        *ev = evq[evq_head % EVQ];
    evq_head++;
    return 1;
}
