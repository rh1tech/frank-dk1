/*
 * frank-dk1 — kfx_gpoly_draw.h against the engine's draw_gpoly(): random
 * triangles, the same pixels expected (tools/gpoly_test.sh builds and runs)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef unsigned char uchar;
struct PolyPoint { int X, Y, U, V, S; };
static unsigned char *poly_screen, *vec_map, *vec_screen, *render_fade_tables;
static int vec_screen_width, vec_window_width, vec_window_height;
static unsigned char vec_mode = 5;
static unsigned char *LOC_poly_screen, *LOC_vec_map, *LOC_vec_screen;
static int LOC_vec_screen_width, LOC_vec_window_width, LOC_vec_window_height;
#define ERRORLOG(...) abort()
#include "gpoly_engine.inc" /* bflib_render_gpoly.c, 32-bit longs */
#include "../src/port/kfx_gpoly.h"
#include "../src/port/kfx_gpoly_draw.h"

#define W 320
#define H 200
#define PAD 320 * 300
static uint8_t a[PAD * 2 + W * H], b[PAD * 2 + W * H], tex[256 * 256], fade[65536];

static int rnd(int lo, int hi) { return lo + (int)(arc4random_uniform((unsigned)(hi - lo + 1))); }

int main(int argc, char **argv)
{
    int n = argc > 1 ? atoi(argv[1]) : 1000000, bad = 0, drawn = 0, px = 0;
    int ww = W, wh = H;
    for (int i = 0; i < 65536; i++) tex[i] = (uint8_t)rnd(0, 255), fade[i] = (uint8_t)rnd(1, 255);
    vec_screen = a + PAD; vec_screen_width = W; vec_map = tex; render_fade_tables = fade;
    kgp_target_t t = {b + PAD, fade, W, ww, wh};
    for (int k = 0; k < n; k++) {
        int size = k % 3 == 0 ? 8 : k % 3 == 1 ? 40 : 150, cx = rnd(-30, W + 30), cy = rnd(-30, H + 30);
        struct PolyPoint p[3];
        kgp_tri_uv_t q;
        const int how = k % 5 < 2 ? k % 5 : KGP_UV; /* a tile's halves, or any corners */
        const bool lower = how == KGP_LOWER;
        q.t.kind = (uint8_t)how;
        static const uint8_t U[2][3] = {{0, 31, 31}, {31, 0, 0}}, V[2][3] = {{0, 0, 31}, {31, 31, 0}};
        for (int i = 0; i < 3; i++) {
            q.t.x[i] = (int16_t)(cx + rnd(-size, size)); q.t.y[i] = (int16_t)(cy + rnd(-size, size));
            q.u[i] = how == KGP_UV ? (uint8_t)rnd(0, 31) : U[lower][i];
            q.v[i] = how == KGP_UV ? (uint8_t)rnd(0, 31) : V[lower][i]; q.t.s[i] = (uint8_t)rnd(0, 63);
            p[i].X = q.t.x[i]; p[i].Y = q.t.y[i];
            p[i].U = q.u[i] << 16 | 0xFFFF; p[i].V = q.v[i] << 16 | 0xFFFF; p[i].S = q.t.s[i] << 16;
        }
        vec_window_width = t.win_w; vec_window_height = t.win_h;
        draw_gpoly(&p[0], &p[1], &p[2]);
        kgp_draw(&t, &q.t, tex, 5);
        kgp_draw(&t, &q.t, tex, 10);
        /* (rows of the window only: the engine may touch the row below) */
        int diff = 0, any = 0, first = -1;
        for (int i = 0; i < W * H; i++) {
            uint8_t x = a[PAD + i], y = b[PAD + i];
            any += x != 0;
            if (i < W && !x && y) continue; /* (its guard drops spans near the picture's first pixel) */
            if (x != y) { diff++; if (first < 0) first = i; }
        }
        for (int i = 0; i < PAD; i++)
            if (b[i] || b[PAD + W * H + i]) { printf("outside\n"); return 1; }
        drawn += any != 0; px += any;
        if (diff && bad++ < 8)
            printf("%d: %d of %d differ, first %d,%d: (%d,%d)(%d,%d)(%d,%d) s %d %d %d %s\n", k, diff, any, first % W, first / W,
                   q.t.x[0], q.t.y[0], q.t.x[1], q.t.y[1], q.t.x[2], q.t.y[2], q.t.s[0], q.t.s[1], q.t.s[2], how == KGP_UV ? "uv" : lower ? "lower" : "upper");
        memset(a, 0, sizeof a); memset(b, 0, sizeof b);
    }
    printf("%d triangles, %d drawn, %d pixels, %d different\n", n, drawn, px, bad);
    return bad != 0;
}
