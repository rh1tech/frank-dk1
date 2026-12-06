/*
 * frank-dk1 — the progress screen (kfx_progress.h). It is drawn in SRAM
 * (the second half of fsdl2.c's frame buffer, 320x240) with a palette of its
 * own and shown by core 1 instead of the game's frame (kv_show_overlay), so
 * it stays up while the flash is written, when neither the flash nor the
 * PSRAM can be read. The text is frank-sdk's 8x8 font, each pixel 2x2 on
 * the HDMI.
 *
 * The loads have no measure of their own: the engine's steps (main_game.c,
 * and each config file, config.c; marked frank-dk1) set the bar at their
 * share of the time measured on the M2, each step's time on the console;
 * on the game's own loading screen at boot the clock moves it as well
 * (the last 13 s of that load have no steps).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "kfx_progress.h"

#include <stdio.h>
#include <string.h>
#include "kfx_video.h"
#include "pico/stdlib.h"
#include "../../frank-sdk/drivers/video/composite/font8x8.h"

#define W 320
#define H 240
#define BAR_X 40
#define BAR_Y 118
#define BAR_W 240
#define BAR_H 10

enum { C_BACK, C_FRAME, C_EMPTY, C_FILL, C_TITLE, C_TEXT };
static const uint8_t pal[6 * 3] = {
    0, 0, 0,       /* back */
    120, 96, 64,   /* the bar's frame */
    40, 28, 20,    /* its empty part */
    230, 90, 20,   /* its full part */
    240, 200, 120, /* the title */
    170, 150, 120, /* the line under the bar */
};

uint8_t *kfx_overlay_frame(void); /* fsdl2.c */
bool kfx_menu_fill(int x, int y, int w, int h, uint8_t c);
int kfx_menu_colour(int r, int g, int b);

static bool shown, ending, part_alone;
/* the bar on the game's own loading screen instead (kfx_progress_begin_onscreen) */
static bool onscreen, onscreen_paused;
static uint32_t on_expect_us; /* the load's time as measured: the bar by the clock too */
static uint8_t on_c[3]; /* its frame, empty part, full part: the screen's nearest colours */
#define ON_X 120
#define ON_Y 452
#define ON_W 400
#define ON_H 8
static char title[40], detail[48], main_detail[48];
static int permille = -1000, main_permille, drawn = -1000;
static uint32_t t_begin, t_step;
static int range_from, range_to, range_steps, range_done;

static void text(uint8_t *f, int y, const char *s, uint8_t c)
{
    int n = (int)strlen(s);
    if (n > W / 8)
        n = W / 8;
    int x = (W - n * 8) / 2;
    for (int i = 0; i < n; i++, x += 8) {
        const uint8_t *g = &font_8x8[(uint8_t)s[i] * 8];
        for (int r = 0; r < 8; r++)
            for (int b = 0; b < 8; b++)
                if (g[r] >> b & 1) /* the leftmost pixel in bit 0 */
                    f[(y + r) * W + x + b] = c;
    }
}

static void fill(uint8_t *f, int x, int y, int w, int h, uint8_t c)
{
    for (int r = 0; r < h; r++)
        memset(f + (y + r) * W + x, c, (size_t)w);
}

static void draw(void)
{
    if (onscreen) {
        int p = permille < 0 ? 0 : permille > 1000 ? 1000 : permille;
        int full = ON_W * p / 1000;
        kfx_menu_fill(ON_X - 2, ON_Y - 2, ON_W + 4, ON_H + 4, on_c[0]);
        kfx_menu_fill(ON_X, ON_Y, ON_W, ON_H, on_c[1]);
        if (full)
            kfx_menu_fill(ON_X, ON_Y, full, ON_H, on_c[2]);
        drawn = permille;
        return;
    }
    uint8_t *f = kfx_overlay_frame();
    memset(f, C_BACK, W * H);
    text(f, BAR_Y - 22, title, C_TITLE);
    fill(f, BAR_X - 2, BAR_Y - 2, BAR_W + 4, BAR_H + 4, C_FRAME);
    fill(f, BAR_X, BAR_Y, BAR_W, BAR_H, C_EMPTY);
    int p = permille < 0 ? 0 : permille > 1000 ? 1000 : permille;
    fill(f, BAR_X, BAR_Y, BAR_W * p / 1000, BAR_H, C_FILL);
    text(f, BAR_Y + BAR_H + 10, detail, C_TEXT);
    drawn = permille;
}

/* drawn again when the bar has moved a pixel or the text changed */
static void update(bool text_changed)
{
    if (!shown)
        return;
    if (text_changed || (permille - drawn) * (onscreen ? ON_W : BAR_W) / 1000 != 0)
        draw();
}

void kfx_progress_begin_onscreen(int steps, int steps_permille, uint32_t expect_ms)
{
    on_expect_us = expect_ms * 1000u;
    on_c[0] = (uint8_t)kfx_menu_colour(120, 96, 64);
    on_c[1] = (uint8_t)kfx_menu_colour(30, 20, 14);
    on_c[2] = (uint8_t)kfx_menu_colour(230, 90, 20);
    onscreen = true;
    shown = true;
    ending = false;
    permille = 0;
    t_begin = t_step = time_us_32();
    if (!kfx_menu_fill(0, 0, 0, 0, 0)) { /* not the menus' mode */
        onscreen = shown = false;
        return;
    }
    draw();
    kfx_progress_range(steps_permille, steps);
    printf("progress: the game's own loading screen\n");
}

void kfx_progress_begin(const char *t)
{
    onscreen = false;
    snprintf(title, sizeof(title), "%s", t);
    detail[0] = 0;
    permille = 0;
    ending = false;
    t_begin = t_step = time_us_32();
    draw();
    if (!shown) {
        shown = true;
        kv_show_overlay(kfx_overlay_frame(), pal, 3);
    }
    printf("progress: %s\n", title);
}

void kfx_progress_set(int pm, const char *d)
{
    if (!shown)
        return;
    uint32_t now = time_us_32();
    printf("progress: %d.%d%% after %lu ms (%lu ms in all)%s%s\n", pm / 10, pm % 10,
           (unsigned long)((now - t_step) / 1000), (unsigned long)((now - t_begin) / 1000), d ? ": " : "",
           d ? d : "");
    t_step = now;
    permille = pm;
    bool changed = false;
    if (d && strcmp(d, detail) != 0) {
        snprintf(detail, sizeof(detail), "%s", d);
        changed = true;
    }
    update(changed);
}

void kfx_progress_range(int to, int steps)
{
    range_from = permille;
    range_to = to;
    range_steps = steps > 0 ? steps : 1;
    range_done = 0;
}

void kfx_progress_step(const char *name)
{
    if (!shown || ending)
        return;
    range_done++; /* counted past the range too (the bar stays at its end) */
    uint32_t now = time_us_32();
    printf("progress: step %d of %d: %s, %lu ms\n", range_done, range_steps, name ? name : "",
           (unsigned long)((now - t_step) / 1000));
    t_step = now;
    int d = range_done < range_steps ? range_done : range_steps;
    int pm = range_from + (range_to - range_from) * d / range_steps;
    if (pm > permille)
        permille = pm;
    update(false);
}

void kfx_progress_tick(void)
{
    if (!onscreen || !shown || !on_expect_us)
        return;
    uint32_t el = time_us_32() - t_begin;
    int by_time = (int)((uint64_t)el * 1000 / on_expect_us);
    if (by_time > 980)
        by_time = 980; /* the rest when it is done */
    if (by_time > permille) {
        permille = by_time;
        update(false);
    }
}

void kfx_progress_end(void)
{
    if (!shown)
        return;
    kfx_progress_set(1000, NULL);
    ending = true;
}

void kfx_progress_part_begin(const char *d)
{
    onscreen_paused = onscreen && shown && !ending;
    part_alone = !shown || ending || onscreen;
    if (part_alone) {
        kfx_progress_begin("Preparing the game's files");
    } else {
        main_permille = permille;
        snprintf(main_detail, sizeof(main_detail), "%s", detail);
    }
    snprintf(detail, sizeof(detail), "%s", d);
    permille = 0;
    draw();
}

void kfx_progress_part(uint32_t done, uint32_t total)
{
    if (!shown || !total)
        return;
    permille = (int)((uint64_t)done * 1000 / total);
    update(false);
}

void kfx_progress_part_end(void)
{
    if (!shown)
        return;
    if (part_alone) {
        /* nothing behind it: the screen goes now (the game's frame shows) */
        shown = false;
        ending = false;
        kv_show_overlay(NULL, NULL, 0);
        if (onscreen_paused) { /* the loading screen's bar again (its range is gone) */
            onscreen_paused = false;
            onscreen = shown = true;
            draw();
        }
        return;
    }
    permille = main_permille;
    snprintf(detail, sizeof(detail), "%s", main_detail);
    draw();
}

bool kfx_progress_flip(void)
{
    if (onscreen) {
        /* the game draws its own frames again: the bar is done */
        if (shown)
            printf("progress: loading screen done after %lu ms, %d steps\n",
                   (unsigned long)((time_us_32() - t_begin) / 1000), range_done);
        onscreen = shown = ending = false;
        return false;
    }
    if (!shown || !ending)
        return false;
    shown = false;
    ending = false;
    return true;
}
