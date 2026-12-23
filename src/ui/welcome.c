/*
 * frank-dk1 — the welcome screen (see welcome.h): the heart of a dungeon
 * between its pillars, one still picture (tools/mkscene.py), with the
 * lettering over it. It lives by its palette alone: the heart beats, the
 * torches flicker, and nothing is drawn.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "welcome.h"

#include <stdio.h>
#include <string.h>

#include "dklogo.h"
#include "fonts/scene_pixels.h"
#include "ui_core.h"

#define FRANK_Y 14
#define KEEPER_Y 52
#define NOTICE_Y 396
#define HINT_Y 424
#define FOOT1_Y 446
#define FOOT2_Y 466
#define SHOWN_MS 10000

_Static_assert(SCENE_N <= ART_COLORS, "the scene's colours");

static void outlined_center(const font_t *f, int y, const char *s, uint8_t r) {
    const int w = text_width(f, s, -1), x = GFX_W / 2 - w / 2;
    for (int dy = -2; dy <= 2; dy++)
        for (int dx = -2; dx <= 2; dx++)
            if (dx * dx + dy * dy <= 5 && (dx || dy)) text_draw(f, x + dx, y + dy, s, RAMP_SHADOW);
    text_draw(f, x, y, s, r);
}

/* the scene's colours at a time: the red ones beat (two beats and a rest, as
 * the game's heart), the others waver with the torches */
static void light(uint32_t ms) {
    static const uint8_t beat[24] = {0, 26, 64, 90, 78, 52, 34, 44, 66, 74, 58, 38, 24, 14, 8, 4, 2, 0, 0, 0, 0, 0, 0, 0};
    const uint32_t t = ms % 1440 * 24 / 1440, f = ms % 1440 * 24 % 1440;
    const int b = (int)((beat[t] * (1440 - f) + beat[(t + 1) % 24] * f) / 1440);   /* 0..90 */
    static int waver;
    static uint32_t seed = 1;
    seed = seed * 1103515245u + 12345u;
    waver += (int)(seed >> 16 & 7) - 3 - waver / 5;                                /* about -12..12 */
    for (int i = 0; i < SCENE_N; i++) {
        const uint32_t c = scene_rgb[i];
        const int r = (int)(c >> 16), g = (int)(c >> 8 & 255), bl = (int)(c & 255);
        const int red = r ? (r - g) * 256 / r : 0, heart = red > 110 ? (red - 110) * 2 : 0;   /* 0..290 */
        const int h = heart > 256 ? 256 : heart;
        const int k = 256 + ((b - 30) * h >> 8) + (waver * (256 - h) >> 8);
        const int nr = r * k >> 8, ng = g * k >> 8, nb = bl * k >> 8;
        pal_set(ART_BASE + i, (uint32_t)(nr > 255 ? 255 : nr) << 16 | (uint32_t)(ng > 255 ? 255 : ng) << 8 | (uint32_t)(nb > 255 ? 255 : nb));
    }
}

bool welcome_run(const char *board, const char *version, const char *clocks, const char *notice) {
    theme_load_palette();
    for (int y = 0; y < GFX_H; y++) {
        ui_hal_pace();
        const uint8_t *s = scene_px + y * GFX_W;
        uint8_t *d = ui_back + y * GFX_W;
        for (int x = 0; x < GFX_W; x++) d[x] = (uint8_t)(ART_BASE + s[x]);
    }
    dklogo_draw((GFX_W - dklogo_width(LOGO_FRANK_BIG)) / 2, FRANK_Y, LOGO_FRANK_BIG);
    dklogo_draw((GFX_W - dklogo_width(LOGO_KEEPER_BIG)) / 2, KEEPER_Y, LOGO_KEEPER_BIG);
    if (notice) outlined_center(&font_bold, NOTICE_Y, notice, RAMP_ACCENT);
    outlined_center(&font_bold, HINT_Y, "F12, or Home on a gamepad: settings", RAMP_TEXT);
    /* the version, the board and its clocks, and the author, at the foot */
    char foot[96];
    snprintf(foot, sizeof foot, "v%s  \xC2\xB7  %s  \xC2\xB7  %s", version, board, clocks);
    outlined_center(&font_small, FOOT1_Y, foot, RAMP_TEXT);
    outlined_center(&font_small, FOOT2_Y, "\xC2\xA9 2026 Mikhail Matveev, https://rh1.tech", RAMP_TEXT);
    light(0);
    ui_mouse_show(false);
    ui_show(0);
    ui_present();
    ui_input_flush();
    ui_fade_in(16);

    const uint32_t t0 = ui_hal_ms();
    uint32_t in = 0;
    for (uint32_t n = 0; ui_hal_ms() - t0 < SHOWN_MS; n++) {
        in = ui_input(NULL);
        if (in & UI_BTN_MOUSE && !ui_clicked) in &= ~UI_BTN_MOUSE;
        if (in) break;
        if (n % 2 == 0) {
            light(ui_hal_ms() - t0);
            ui_show(256);
        }
        ui_hal_wait_vblank();
    }
    ui_fade_out(16);
    ui_mouse_show(true);
    return in & (UI_BTN_MENU | UI_BTN_START | UI_BTN_SELECT);
}
