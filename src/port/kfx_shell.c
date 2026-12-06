/*
 * frank-dk1 — the firmware's own screens (kfx_shell.h): welcome and errors,
 * at the full 640x480, drawn before any game data is read, so every pixel
 * is made here (frank-war2's shell, in Dungeon Keeper's colours). A dungeon
 * wall of rough stone lit by two torches, a red orb pulsing between them,
 * the title in fire and gold, and the boot's log on a carved stone panel.
 * It moves without redrawing: the flames flicker, the wall's light with
 * them, and the orb beats, all palette steps.
 *
 * The picture is drawn in PSRAM and shown as the menus are (fsdl2.c,
 * kv_set_source_split): its even rows copied into fsdl2's SRAM frame, its odd
 * rows into a PSRAM half core 1 reads ahead of the beam.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "kfx_shell.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "frank/input.h"
#include "frank/platform.h"
#include "hardware/xip_cache.h"
#include "kfx_video.h"
#include "pico/stdlib.h"
#include "../../frank-sdk/drivers/video/composite/font8x8.h"

#define W 640
#define H 480

/* the palette's parts */
enum {
    P_BLACK = 0,
    P_STONE = 1,    /* 1..48 the wall, dark to lit */
    P_FIRE = 64,    /* 64..79 the flames, dim red to white */
    P_GOLD = 80,    /* 80..111 the title, dark red through orange to pale gold */
    P_ORB = 112,    /* 112..127 the orb, dark crimson to its bright core */
    P_PANEL = 128,  /* 128..143 the panel's stone */
    P_FRAME = 144,  /* 144..151 its bronze frame, dark to bright */
    P_IRON = 152,   /* 152..155 the torches' brackets */
};
enum { T_TEXT = 160, T_HI, T_ERR, T_DIM, T_WHITE, T_BAR, T_SHADOW, T_SUB };
#define STONE_N 48

/* the log on the panel */
#define PX0 40
#define PY0 236
#define PX1 600
#define PY1 420
#define LOG_X (PX0 + 18)
#define LOG_Y (PY0 + 14)
#define LINE_H 11
#define LOG_COLS ((PX1 - PX0 - 36) / 8)
#define LOG_ROWS ((PY1 - PY0 - 24) / LINE_H)

char kfx_last_error[160];

static uint8_t *canvas;    /* the picture, PSRAM */
static uint8_t *odd;       /* its odd rows as core 1 reads them (PSRAM, uncached) */
static uint8_t base[256][3];
static uint8_t pal[256][3];
static bool active;
static uint32_t shown_us, last_tick_us, tick_no;
static char log_line[LOG_ROWS][LOG_COLS + 1];
static uint8_t log_ink[LOG_ROWS];
static int log_n, log_top; /* lines, and the first row free of the error's */
static int fire_jit, flicker = 256;

uint8_t *kfx_vbuf(void); /* fsdl2.c: its SRAM frame, the even rows */

static uint32_t hash(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* value noise, 0..255, on a grid of S pixels */
static int noise(int x, int y, int s, uint32_t seed)
{
    int gx = x / s, gy = y / s, fx = (x % s) * 256 / s, fy = (y % s) * 256 / s;
    int a = hash(gx * 73856093u ^ gy * 19349663u ^ seed) & 255;
    int b = hash((gx + 1) * 73856093u ^ gy * 19349663u ^ seed) & 255;
    int c = hash(gx * 73856093u ^ (gy + 1) * 19349663u ^ seed) & 255;
    int d = hash((gx + 1) * 73856093u ^ (gy + 1) * 19349663u ^ seed) & 255;
    int top = a + ((b - a) * fx >> 8), bot = c + ((d - c) * fx >> 8);
    return top + ((bot - top) * fy >> 8);
}

static void ramp(int first, int n, const uint8_t from[3], const uint8_t to[3])
{
    for (int i = 0; i < n; i++)
        for (int k = 0; k < 3; k++)
            base[first + i][k] = (uint8_t)(from[k] + (to[k] - from[k]) * i / (n > 1 ? n - 1 : 1));
}

static void build_palette(void)
{
    memset(base, 0, sizeof(base));
    /* the wall: cold dark stone to warm torchlit */
    ramp(P_STONE, 24, (const uint8_t[]){6, 5, 6}, (const uint8_t[]){60, 46, 36});
    ramp(P_STONE + 24, 24, (const uint8_t[]){64, 49, 38}, (const uint8_t[]){170, 120, 70});
    ramp(P_FIRE, 6, (const uint8_t[]){90, 10, 0}, (const uint8_t[]){230, 70, 0});
    ramp(P_FIRE + 6, 6, (const uint8_t[]){240, 90, 0}, (const uint8_t[]){255, 200, 40});
    ramp(P_FIRE + 12, 4, (const uint8_t[]){255, 220, 90}, (const uint8_t[]){255, 255, 220});
    ramp(P_GOLD, 12, (const uint8_t[]){70, 6, 0}, (const uint8_t[]){220, 70, 0});
    ramp(P_GOLD + 12, 12, (const uint8_t[]){230, 90, 0}, (const uint8_t[]){255, 190, 50});
    ramp(P_GOLD + 24, 8, (const uint8_t[]){255, 200, 70}, (const uint8_t[]){255, 245, 190});
    ramp(P_ORB, 8, (const uint8_t[]){20, 0, 0}, (const uint8_t[]){150, 10, 10});
    ramp(P_ORB + 8, 8, (const uint8_t[]){170, 20, 15}, (const uint8_t[]){255, 170, 140});
    ramp(P_PANEL, 16, (const uint8_t[]){14, 12, 12}, (const uint8_t[]){46, 40, 36});
    ramp(P_FRAME, 8, (const uint8_t[]){40, 24, 8}, (const uint8_t[]){220, 170, 80});
    ramp(P_IRON, 4, (const uint8_t[]){10, 10, 12}, (const uint8_t[]){70, 66, 64});
    static const uint8_t inks[8][3] = {
        {214, 196, 160}, /* text: parchment */
        {255, 200, 70},  /* highlight: gold */
        {255, 84, 60},   /* error: red */
        {130, 112, 92},  /* dim */
        {255, 255, 255}, /* white */
        {130, 12, 6},    /* the error's bar */
        {0, 0, 0},       /* shadow */
        {190, 150, 100}, /* the subtitle */
    };
    memcpy(base[T_TEXT], inks, sizeof(inks));
}

/* ---- drawing into the canvas ---- */
static inline void put(int x, int y, uint8_t c)
{
    if ((unsigned)x < W && (unsigned)y < H)
        canvas[y * W + x] = c;
}

static void rect(int x, int y, int w, int h, uint8_t c)
{
    for (int r = y; r < y + h; r++)
        if ((unsigned)r < H)
            memset(canvas + r * W + clampi(x, 0, W), c, (size_t)(clampi(x + w, 0, W) - clampi(x, 0, W)));
}

/* one 8x8 glyph, each pixel SX x SY; INK, or the gradient from INK when GRAD */
static void glyph(int x, int y, unsigned char ch, int sx, int sy, uint8_t ink, int grad)
{
    const uint8_t *g = &font_8x8[ch * 8];
    for (int r = 0; r < 8; r++)
        for (int b = 0; b < 8; b++)
            if (g[r] >> b & 1) /* the leftmost pixel in bit 0 */
                for (int yy = 0; yy < sy; yy++) {
                    uint8_t c = grad ? (uint8_t)(ink + (r * sy + yy) * (grad - 1) / (8 * sy - 1)) : ink;
                    for (int xx = 0; xx < sx; xx++)
                        put(x + b * sx + xx, y + r * sy + yy, c);
                }
}

static void text(int x, int y, const char *s, int sx, int sy, uint8_t ink, int grad)
{
    for (; *s; s++, x += 8 * sx)
        glyph(x, y, (unsigned char)*s, sx, sy, ink, grad);
}

static int text_w(const char *s, int sx) { return (int)strlen(s) * 8 * sx; }

/* a title: outlined, shadowed, filled with a gradient */
static void title_text(int y, const char *s, int sx, int sy, uint8_t ink, int grad)
{
    int x = (W - text_w(s, sx)) / 2;
    text(x + sx + 3, y + sy + 3, s, sx, sy, T_SHADOW, 0);
    for (int dy = -2; dy <= 2; dy++)
        for (int dx = -2; dx <= 2; dx++)
            if (dx || dy)
                text(x + dx, y + dy, s, sx, sy, P_BLACK, 0);
    text(x, y, s, sx, sy, ink, grad);
}

/* ---- the picture ---- */
#define TORCH_L_X 92
#define TORCH_R_X 548
#define TORCH_Y 150
#define ORB_X 320
#define ORB_Y 168
#define ORB_R 36

static void wall(void)
{
    for (int y = 0; y < H; y++) {
        /* courses of stone, 30..38 pixels high, each its own seed */
        int course = 0, cy = 0, ch = 34;
        while (cy + ch <= y) {
            cy += ch;
            course++;
            ch = 30 + (int)(hash(course * 7919u) % 9);
        }
        int in_y = y - cy;
        uint32_t cseed = hash(course * 104729u);
        uint8_t *row = canvas + y * W;
        int bx = -(int)(cseed % 60), bw = 0, brick = 0;
        for (int x = 0; x < W; x++) {
            while (x >= bx + bw) {
                bx += bw;
                brick++;
                bw = 44 + (int)(hash(cseed ^ brick * 2654435761u) % 50);
            }
            int in_x = x - bx;
            uint32_t bseed = hash(cseed ^ brick * 40503u);
            /* the stone: its own tone, rough, worn at the edges */
            int v = 120 + (int)(bseed % 70) + (noise(x, y, 7, bseed) - 128) / 3 + (noise(x, y, 23, 99) - 128) / 4;
            int edge = in_x < in_y ? in_x : in_y;
            int edge2 = (bw - 1 - in_x) < (ch - 1 - in_y) ? (bw - 1 - in_x) : (ch - 1 - in_y);
            if (in_y < 2 || in_x < 2)
                v = 18; /* mortar */
            else if (edge < 4)
                v += 26; /* the lit top-left edge */
            else if (edge2 < 4)
                v -= 40; /* its shadow */
            /* the light: two torches and the orb, and the dark around */
            int dl = (x - TORCH_L_X) * (x - TORCH_L_X) + (y - TORCH_Y) * (y - TORCH_Y);
            int dr = (x - TORCH_R_X) * (x - TORCH_R_X) + (y - TORCH_Y) * (y - TORCH_Y);
            int dor = (x - ORB_X) * (x - ORB_X) + (y - ORB_Y) * (y - ORB_Y);
            int light = 30 + 230 * 9000 / (9000 + dl) + 230 * 9000 / (9000 + dr) + 90 * 4000 / (4000 + dor);
            int lum = v * light / 256;
            row[x] = (uint8_t)(P_STONE + clampi(lum * STONE_N / 256, 0, STONE_N - 1));
        }
    }
}

static void torch(int cx)
{
    /* the bracket: an iron cup on a bar into the wall */
    rect(cx - 3, TORCH_Y + 18, 6, 34, P_IRON + 1);
    rect(cx - 2, TORCH_Y + 18, 2, 34, P_IRON + 2);
    rect(cx - 12, TORCH_Y + 10, 24, 10, P_IRON + 1);
    rect(cx - 12, TORCH_Y + 10, 24, 2, P_IRON + 3);
    rect(cx - 9, TORCH_Y + 20, 18, 3, P_IRON);
    /* the flame: a drop, hottest low in its middle */
    for (int y = -46; y < 12; y++)
        for (int x = -16; x <= 16; x++) {
            int h = 12 - y; /* 0..58 from its base */
            int half = h < 16 ? 4 + h * 9 / 16 : 13 * (58 - h) / 42;
            half += (noise(x + cx, y * 2, 6, 7) - 128) * 3 / 128;
            if (abs(x) > half || half <= 0)
                continue;
            int heat = 15 - abs(x) * 10 / (half + 1) - h * 9 / 58 + (noise(x + cx, y, 5, 3) - 128) / 64;
            put(cx + x, TORCH_Y + y, (uint8_t)(P_FIRE + clampi(heat, 0, 15)));
        }
}

static void orb(void)
{
    for (int y = -ORB_R - 1; y <= ORB_R + 1; y++)
        for (int x = -ORB_R - 1; x <= ORB_R + 1; x++) {
            int d2 = x * x + y * y;
            if (d2 > ORB_R * ORB_R)
                continue;
            /* lit from above left: brighter there, and the core */
            int d = 0;
            while ((d + 1) * (d + 1) <= d2)
                d++;
            int lv = 15 - d * 12 / ORB_R + (-x - y) / (ORB_R / 2) + (noise(x + 80, y + 80, 6, 11) - 128) / 96;
            put(ORB_X + x, ORB_Y + y, (uint8_t)(P_ORB + clampi(lv, 0, 15)));
        }
    /* its shine */
    for (int y = -5; y <= 5; y++)
        for (int x = -7; x <= 7; x++)
            if (x * x * 25 + y * y * 49 <= 1225)
                put(ORB_X - 12 + x, ORB_Y - 14 + y, P_ORB + 15);
    /* the stone it sits in */
    for (int y = ORB_R - 6; y <= ORB_R + 10; y++)
        for (int x = -ORB_R + 6; x <= ORB_R - 6; x++)
            put(ORB_X + x, ORB_Y + y, (uint8_t)(P_FRAME + clampi(5 - (y - ORB_R + 6) / 3 - abs(x) / 12, 0, 7)));
}

static void panel(void)
{
    for (int i = 0; i < 4; i++) { /* the bronze frame, bevelled */
        uint8_t hi = (uint8_t)(P_FRAME + 7 - i), lo = (uint8_t)(P_FRAME + 2 - i / 2);
        rect(PX0 + i, PY0 + i, PX1 - PX0 - 2 * i, 1, hi);
        rect(PX0 + i, PY0 + i, 1, PY1 - PY0 - 2 * i, hi);
        rect(PX0 + i, PY1 - 1 - i, PX1 - PX0 - 2 * i, 1, lo);
        rect(PX1 - 1 - i, PY0 + i, 1, PY1 - PY0 - 2 * i, lo);
    }
}

/* the panel's inside, from row Y0 down: its stone, then the log's lines */
static void panel_inside(void)
{
    for (int y = PY0 + 4; y < PY1 - 4; y++)
        for (int x = PX0 + 4; x < PX1 - 4; x++)
            canvas[y * W + x] = (uint8_t)(P_PANEL + clampi(6 + (noise(x, y, 9, 21) - 128) / 40 +
                                                               (noise(x, y, 3, 5) - 128) / 90, 0, 15));
}

static void draw_log(void)
{
    panel_inside();
    for (int i = 0; i < log_n; i++) {
        int y = LOG_Y + i * LINE_H;
        text(LOG_X + 1, y + 1, log_line[i], 1, 1, T_SHADOW, 0);
        text(LOG_X, y, log_line[i], 1, 1, log_ink[i], 0);
    }
}

/* the canvas's rows Y0..Y1 to where core 1 reads them */
static void present(int y0, int y1)
{
    uint8_t *even = kfx_vbuf(), *o = kv_uncached(odd);
    for (int y = y0; y < y1; y++) {
        if (y & 1)
            memcpy(o + (y >> 1) * W, canvas + y * W, W);
        else
            memcpy(even + (y >> 1) * W, canvas + y * W, W);
    }
}

static void draw_all(void)
{
    wall();
    torch(TORCH_L_X);
    torch(TORCH_R_X);
    orb();
    title_text(28, "DUNGEON KEEPER", 4, 5, P_GOLD, 32);
    const char *sub = "KeeperFX " "1.4.0" " on the FRANK RP2350";
    text((W - text_w(sub, 2)) / 2 + 2, 86, sub, 2, 2, T_SHADOW, 0);
    text((W - text_w(sub, 2)) / 2, 84, sub, 2, 2, T_SUB, 0);
    panel();
    draw_log();
    /* who made what; where it comes from */
    static const char *const credit[] = {
        "Dungeon Keeper (c) 1997 Bullfrog Productions / Electronic Arts",
        "KeeperFX (c) the KeeperFX team, GPL-2.0: github.com/dkfans/keeperfx",
        "frank-dk1 " FW_VERSION " (c) 2026 Mikhail Matveev, GPL-2.0: github.com/rh1tech/frank-dk1",
    };
    for (int i = 0; i < 3; i++) {
        int y = 430 + i * 14;
        text((W - text_w(credit[i], 1)) / 2 + 1, y + 1, credit[i], 1, 1, T_SHADOW, 0);
        text((W - text_w(credit[i], 1)) / 2, y, credit[i], 1, 1, i == 2 ? T_SUB : T_DIM, 0);
    }
}

/* ---- the screen ---- */
void kfx_shell_welcome(void)
{
    if (!canvas)
        canvas = frank_psram_malloc(W * H);
    if (!odd) {
        odd = frank_psram_malloc(W * H / 2);
        if (odd) {
            xip_cache_clean_range((uintptr_t)odd - XIP_BASE, W * H / 2);
            xip_cache_invalidate_range((uintptr_t)odd - XIP_BASE, W * H / 2);
        }
    }
    if (!canvas || !odd)
        return; /* the console has the log all the same */
    log_n = log_top = 0;
    build_palette();
    memcpy(pal, base, sizeof(pal));
    draw_all();
    present(0, H);
    kv_set_palette(&pal[0][0], 3);
    kv_set_source_split(kfx_vbuf(), odd, H);
    active = true;
    shown_us = last_tick_us = time_us_32();
}

static void add_line(const char *s, uint8_t ink)
{
    if (log_n == LOG_ROWS) {
        /* scrolled: the error's lines (above log_top) stay */
        memmove(log_line[log_top], log_line[log_top + 1], (size_t)(LOG_ROWS - 1 - log_top) * sizeof(log_line[0]));
        memmove(&log_ink[log_top], &log_ink[log_top + 1], (size_t)(LOG_ROWS - 1 - log_top));
        log_n--;
    }
    snprintf(log_line[log_n], sizeof(log_line[0]), "%s", s);
    log_ink[log_n++] = ink;
}

/* the text into lines of the panel's width (at spaces), each a log line */
static void add_wrapped(const char *s, uint8_t ink)
{
    while (*s) {
        int n = (int)strcspn(s, "\n");
        if (n > LOG_COLS) {
            n = LOG_COLS;
            while (n > 0 && s[n] != ' ')
                n--;
            if (n == 0)
                n = LOG_COLS;
        }
        char line[LOG_COLS + 1];
        memcpy(line, s, (size_t)n);
        line[n] = 0;
        add_line(line, ink);
        s += n;
        while (*s == ' ' || *s == '\n')
            s++;
    }
}

static void shell_vprint(uint8_t ink, const char *fmt, va_list ap)
{
    char buf[256];
    vsnprintf(buf, sizeof(buf), fmt, ap);
    fputs(buf, stdout);
    if (buf[0] && buf[strlen(buf) - 1] != '\n')
        putchar('\n');
    if (!active)
        return;
    add_wrapped(buf, ink);
    draw_log();
    present(PY0, PY1);
}

void kfx_shell_printf(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    shell_vprint(T_TEXT, fmt, ap);
    va_end(ap);
}

void kfx_shell_highlight(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    shell_vprint(T_HI, fmt, ap);
    va_end(ap);
}

void kfx_shell_warn(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    shell_vprint(T_ERR, fmt, ap);
    va_end(ap);
}

void kfx_shell_error(const char *title, const char *hint)
{
    printf("ERROR: %s: %s\n", title, hint ? hint : "");
    if (!active)
        kfx_shell_welcome();
    if (!active)
        return;
    log_n = 0;
    add_line("", T_TEXT);
    add_line("", T_TEXT);
    if (hint)
        add_wrapped(hint, T_HI);
    add_line("", T_TEXT);
    log_top = log_n;
    draw_log();
    /* the red bar along the panel's top, the title in it */
    rect(PX0 + 4, PY0 + 4, PX1 - PX0 - 8, 26, T_BAR);
    rect(PX0 + 4, PY0 + 29, PX1 - PX0 - 8, 1, P_BLACK);
    int x = (W - text_w(title, 2)) / 2;
    text(x + 2, PY0 + 10, title, 2, 2, T_SHADOW, 0);
    text(x, PY0 + 8, title, 2, 2, T_WHITE, 0);
    present(PY0, PY1);
}

void kfx_shell_tick(void)
{
    frank_watchdog_feed();
    frank_console_poll(NULL, NULL);
    if (!active)
        return;
    uint32_t now = time_us_32();
    if (now - last_tick_us < 33000)
        return;
    last_tick_us = now;
    tick_no++;
    /* the flames: a random walk of their heat, the wall's light following */
    fire_jit = clampi(fire_jit + (int)(hash(tick_no * 31u) % 5) - 2, -3, 2);
    flicker = clampi(flicker + (int)(hash(tick_no * 17u) % 21) - 10, 226, 270);
    for (int i = 0; i < 16; i++)
        memcpy(pal[P_FIRE + i], base[P_FIRE + clampi(i + fire_jit, 0, 15)], 3);
    for (int i = 0; i < STONE_N; i++)
        for (int k = 0; k < 3; k++)
            pal[P_STONE + i][k] = (uint8_t)clampi(base[P_STONE + i][k] * (i < 8 ? 256 : flicker) / 256, 0, 255);
    /* the orb: a heartbeat, two beats and a rest (about 1.2 s) */
    static const uint8_t beat[36] = {150, 190, 240, 255, 230, 190, 170, 200, 235, 245, 220, 190, 165, 155, 150,
                                     148, 146, 145, 144, 143, 142, 142, 141, 141, 140, 140, 140, 141, 142, 143,
                                     144, 145, 146, 147, 148, 149};
    int b = beat[tick_no % 36];
    for (int i = 0; i < 16; i++)
        for (int k = 0; k < 3; k++)
            pal[P_ORB + i][k] = (uint8_t)clampi(base[P_ORB + i][k] * b / 220, 0, 255);
    kv_set_palette(&pal[0][0], 3);
}

bool kfx_shell_any_key(void)
{
    kfx_shell_tick();
    frank_input_poll();
    frank_key_t ev;
    bool hit = false;
    while (frank_input_key(&ev))
        if (ev.down)
            hit = true;
    int dx, dy, wh;
    uint8_t mb;
    static uint8_t last_mb;
    if (frank_input_mouse(&dx, &dy, &wh, &mb)) {
        if (mb & ~last_mb)
            hit = true;
        last_mb = mb;
    }
    return hit;
}

uint32_t kfx_shell_shown_ms(void) { return (time_us_32() - shown_us) / 1000u; }

void kfx_shell_handover(void)
{
    if (!active)
        return;
    active = false;
    kv_set_source(NULL, 0, 0);
    kv_wait_vsync();
    kv_wait_vsync(); /* core 1 off the odd half */
    free(odd);
    odd = NULL;
    free(canvas);
    canvas = NULL;
}
