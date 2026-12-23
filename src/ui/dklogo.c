/*
 * frank-dk1 — the logo (see dklogo.h)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "dklogo.h"

#include <stdint.h>

#include "fonts/logo_pixels.h"
#include "gfx.h"
#include "palette.h"
#include "theme.h"

#define TONES 8   /* of each ramp */

static void ramp_n(int base, const uint32_t *stops, int nstops) {
    for (int i = 0; i < TONES; i++) {
        const int pos = i * (nstops - 1) * 256 / (TONES - 1), k = pos >> 8;
        pal_set(base + i, pal_mix(stops[k], stops[k + 1 < nstops ? k + 1 : k], pos & 255));
    }
}

void dklogo_palette(void) {
    static const uint32_t fire[] = {0x480400, 0xA41400, 0xE83810, 0xFF7830, 0xFFD890};
    static const uint32_t bronze[] = {0x2C1C0C, 0x5C4420, 0x8C7440, 0xC4A868, 0xFFECC0};
    ramp_n(LOGO_BASE, fire, 5);
    ramp_n(LOGO_BASE + TONES, bronze, 5);
}

static const struct {
    const uint8_t *px;
    int w, h;
} logos[] = {
    [LOGO_KEEPER_BIG] = {keeper_big_px, KEEPER_BIG_W, KEEPER_BIG_H},
    [LOGO_FRANK_BIG] = {frank_big_px, FRANK_BIG_W, FRANK_BIG_H},
    [LOGO_KEEPER_SMALL] = {keeper_small_px, KEEPER_SMALL_W, KEEPER_SMALL_H},
    [LOGO_FRANK_SMALL] = {frank_small_px, FRANK_SMALL_W, FRANK_SMALL_H},
};

int dklogo_width(dklogo_t l) { return logos[l].w; }
int dklogo_height(dklogo_t l) { return logos[l].h; }

void dklogo_draw(int x0, int y0, dklogo_t l) {
    uint8_t *fb = gfx_target_buf();
    const int w = logos[l].w;
    for (int y = 0; y < logos[l].h; y++) {
        if ((unsigned)(y0 + y) >= GFX_H) continue;
        for (int x = 0; x < w; x++) {
            const int v = logos[l].px[y * w + x];
            if (!v || (unsigned)(x0 + x) >= GFX_W) continue;
            fb[(y0 + y) * GFX_W + x0 + x] = v == 1 ? C_BLACK : (uint8_t)(LOGO_BASE + v - 2);
        }
    }
}
