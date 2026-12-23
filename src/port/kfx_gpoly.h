/*
 * frank-dk1 — the view's textured triangles, on both cores (kfx_gpoly.c)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KFX_GPOLY_H
#define KFX_GPOLY_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* one triangle: whole pixels, and its corners in the 32x32 tile */
enum { KGP_UPPER, KGP_LOWER, KGP_UV }; /* 0,0 31,0 31,31; 31,31 0,31 0,0; a kgp_tri_uv_t's own */
typedef struct {
    int16_t x[3], y[3];
    uint8_t s[3];           /* the fade table's row, 0..63 */
    uint8_t kind;
} kgp_tri_t;
typedef struct {
    kgp_tri_t t;
    uint8_t u[3], v[3];     /* 0..31 */
} kgp_tri_uv_t;

typedef struct {
    uint8_t *screen;        /* the view's first pixel */
    const uint8_t *fade;    /* 64 tables of 256 */
    int stride, win_w, win_h;
} kgp_target_t;

/* the rows Y with (Y & 3) in the set ROWS (bit 0: Y = 0, 4, ...) */
void kgp_draw(const kgp_target_t *t, const kgp_tri_t *p, const uint8_t *tile, uint32_t rows); /* TILE: in a picture 256 wide */

/* the view: begin; triangles in order; flush
 * before anything else draws; end. Outside begin..end draw at once
 * (kgp_draw). kfx_gpoly_next: the queue's next entry, to be filled in and
 * given with kfx_gpoly_commit. */
extern bool kfx_gpoly_open;
void kfx_gpoly_begin(uint8_t *screen, const uint8_t *fade, int stride, int win_w, int win_h);
kgp_tri_uv_t *kfx_gpoly_next(void);
void kfx_gpoly_commit(const uint8_t *tile);
void kfx_gpoly_add(const kgp_tri_t *t, const uint8_t *tile); /* one that stays where it is until the end */
void kfx_gpoly_flush(void);
void kfx_gpoly_end(void);

/* more SRAM for the tiles kept there, or 0; what is kept forgotten */
void kfx_gpoly_cache_mem(uint8_t *mem, uint32_t size);
void kfx_gpoly_cache_forget(void);

/* core 1's main loop: true if there was work */
bool kfx_gpoly_core1(void);

#ifdef __cplusplus
}
#endif
#endif
