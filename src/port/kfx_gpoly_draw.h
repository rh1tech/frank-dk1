/*
 * frank-dk1 — one textured, shaded triangle: draw_gpoly() (keeperfx/src/
 * bflib_render_gpoly.c, GPL-2.0) with the same arithmetic, so the same
 * pixels, but its state in registers and on the stack, for both cores at
 * once, and only some of the rows. tools/gpoly_test.c compares the two.
 *
 * Positions in the tile and the shade run as one 96-bit number:
 *   w2  bits 8..31 U (its whole part on top), 0..7 V's whole part
 *   w1  bits 16..31 V's fraction, 8..15 the shade, 0..7 its fraction
 *   w0  the rest of the shade's fraction
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KGP_CODE
#define KGP_CODE(name) name
#define KGP_DATA
#define KGP_INLINE static inline
#endif

typedef struct { uint32_t w0; uint64_t w12; } acc_t; /* w12: w2 on top of w1 */

KGP_INLINE void acc_add(acc_t *a, const acc_t *b)
{
    uint32_t w0 = a->w0 + b->w0;
    a->w12 += b->w12 + (w0 < b->w0);
    a->w0 = w0;
}

KGP_INLINE void acc_mla(acc_t *a, const acc_t *b, int n)
{
    /* (N steps at once; modulo 2^96, so a negative N too) */
    uint64_t lo = (uint64_t)b->w0 * (uint32_t)n;
    uint32_t w0 = a->w0 + (uint32_t)lo;
    uint64_t hi = b->w12 * (uint64_t)(int64_t)n + (lo >> 32) - (n < 0 ? (uint64_t)b->w0 : 0);
    a->w12 += hi + (w0 < (uint32_t)lo);
    a->w0 = w0;
}

/* a value's step (16.16) to its place in the 96 bits */
KGP_INLINE acc_t acc_step(int32_t du, int32_t dv, int32_t ds)
{
    acc_t a;
    int64_t val = ((int64_t)dv << 16) + (ds >> 8);
    int32_t high = (int32_t)(val >> 32);
    a.w0 = (uint32_t)ds << 24;
    a.w12 = (uint64_t)(((uint32_t)(du - (high < 0)) << 8) | ((uint32_t)high & 0xFF)) << 32 | (uint32_t)val;
    return a;
}

KGP_INLINE acc_t acc_start(int u, int v, int s)
{
    acc_t a = {0, (uint64_t)((uint32_t)u << 24 | (uint32_t)v) << 32 | (uint32_t)s << 8};
    return a;
}

KGP_INLINE int32_t edge_div(int dx, int dy) { return (int32_t)((uint32_t)dx << 16) / dy; }

/* the engine's ROL16 of a product: >> 16, one more when negative */
KGP_INLINE int32_t mul_step(int32_t d, int32_t f)
{
    int32_t r = (int32_t)(((int64_t)(2 * d) * f) >> 16);
    return r < 0 ? r + 1 : r;
}

KGP_INLINE int32_t recip(int dy) { return dy ? (dy == 1 ? 0x7FFFFFFF : 0x7FFFFFFF / dy) : 0; }

/* (the engine's tile position is one pixel behind the shade's, from the
 * second pixel on: kept) */
KGP_INLINE void span(uint8_t *d, int n, uint64_t w12, uint64_t step, const uint8_t *tex, const uint8_t *fade)
{
#if defined(__ARM_ARCH_8M_MAIN__)
    uint32_t w1 = (uint32_t)w12, w2 = (uint32_t)(w12 >> 32), t, s, i;
    const uint32_t s1 = (uint32_t)step, s2 = (uint32_t)(step >> 32);
#define KGP_PIXEL                          \
    "ldrb  %[t], [%[tex], %[i]]\n"         \
    "and   %[s], %[w1], #0xff00\n"         \
    "uxth  %[i], %[w2], ror #24\n"         \
    "add   %[s], %[s], %[t]\n"             \
    "adds  %[w1], %[w1], %[s1]\n"          \
    "ldrb  %[s], [%[fade], %[s]]\n"        \
    "adc   %[w2], %[w2], %[s2]\n"          \
    "strb  %[s], [%[d]], #1\n"
    __asm volatile(
        "uxth  %[i], %[w2], ror #24\n"
        "lsrs  %[n], %[n], #1\n"
        "bcc   1f\n" KGP_PIXEL
        "1: cbz %[n], 3f\n"
        "2:\n" KGP_PIXEL KGP_PIXEL
        "subs  %[n], %[n], #1\n"
        "bne   2b\n"
        "3:\n"
        : [d] "+r"(d), [n] "+l"(n), [w1] "+r"(w1), [w2] "+r"(w2), [t] "=&r"(t), [s] "=&r"(s), [i] "=&r"(i)
        : [tex] "r"(tex), [fade] "r"(fade), [s1] "r"(s1), [s2] "r"(s2)
        : "cc", "memory");
#undef KGP_PIXEL
#else
    uint32_t at = (uint32_t)(w12 >> 32);
    for (int i = 0; i < n; i++) {
        uint32_t w2 = (uint32_t)(w12 >> 32);
        d[i] = fade[tex[(at << 8 | at >> 24) & 0xFFFF] | ((uint32_t)w12 & 0xFF00)];
        at = w2;
        w12 += step;
    }
#endif
}

void KGP_CODE(kgp_draw)(const kgp_target_t *t, const kgp_tri_t *p, const uint8_t *tex, uint32_t rows)
{
    static const uint8_t KGP_DATA corners[2][6] = {{0, 31, 31, 0, 0, 31}, {31, 0, 0, 31, 31, 0}};
    const uint8_t *pu = p->kind == KGP_UV ? ((const kgp_tri_uv_t *)p)->u : corners[p->kind], *pv = pu + 3;
    int a = 0, b = 1, c = 2, tmp;
    {
        int bax = p->x[1] - p->x[0], bay = p->y[1] - p->y[0], cax = p->x[2] - p->x[0], cay = p->y[2] - p->y[0];
        if (cax * bay - bax * cay >= 0)
            return; /* its back, or no area */
    }
    /* from the top down, equal ones in the engine's order */
    int min_y = p->y[a];
    if (min_y > p->y[b]) { min_y = p->y[b]; tmp = a; a = b; b = tmp; }
    if (min_y > p->y[c]) { tmp = a; a = c; c = tmp; }
    if (p->y[b] > p->y[c]) { tmp = b; b = c; c = tmp; }
    const int ax = p->x[a], ay = p->y[a], bx = p->x[b], by = p->y[b], cx = p->x[c], cy = p->y[c];
    if (ay == cy || cy <= 0 || ay >= t->win_h)
        return;
    const int win_w = t->win_w, win_h = t->win_h;
    const bool clipped = (ax | bx | cx) < 0 || ax > win_w || bx > win_w || cx > win_w;
    const int hac = cy - ay, hab = by - ay, hbc = cy - by;
    const int32_t fca = edge_div(cx - ax, hac);
    const int32_t fba = hab ? edge_div(bx - ax, hab) : 0, fcb = hbc ? edge_div(cx - bx, hbc) : 0;
    const bool left_b = hab * fca + (int32_t)((uint32_t)(ax - bx) << 16) >= 0; /* B on the left */

    /* along a row */
    int32_t du = 0, dv = 0, ds = 0;
    {
        int adj = (bx - ax) * hac;
        if (left_b)
            adj -= 2 * hac;
        int det = (cx - ax) * hab - (hac + adj);
        if (det) {
            int32_t f = 0x7FFFFFFF / det;
            const int us = p->s[a], uu = pu[a], uv = pv[a];
            int64_t r;
            r = 2 * ((int64_t)hab * (p->s[c] - us) - (int64_t)hac * (p->s[b] - us)) * f;
            ds = (int32_t)((r >> 16) + (r < 0));
            r = 2 * ((int64_t)hab * (pu[c] - uu) - (int64_t)hac * (pu[b] - uu)) * f;
            du = (int32_t)((r >> 16) + (r < 0));
            r = 2 * ((int64_t)hab * (pv[c] - uv) - (int64_t)hac * (pv[b] - uv)) * f;
            dv = (int32_t)((r >> 16) + (r < 0));
        }
    }
    const acc_t hstep = acc_step(du, dv, ds);
    uint64_t pstep = hstep.w12;
    if ((ds >> 8) < 0) {
        /* (the engine's span adds 1 there: its "-0x0FFFF" for "-0x10000") */
        int64_t val = ((int64_t)dv << 16) - 0xFFFF + (uint16_t)(ds >> 8);
        int32_t high = (int32_t)(val >> 32);
        pstep = (uint64_t)(((uint32_t)(du - (high < 0)) << 8) | ((uint32_t)high & 0xFF)) << 32 | (uint32_t)val;
    }
    /* down the left edge: A to B, then B to C; or A to C */
    acc_t vstep;
    {
        const int e = left_b ? b : c;
        const int32_t f = recip(left_b ? hab : hac);
        vstep = acc_step(mul_step(pu[e] - pu[a], f), mul_step(pv[e] - pv[a], f), mul_step(p->s[e] - p->s[a], f));
    }
    acc_t pos = acc_start(pu[a], pv[a], p->s[a]);
    int32_t xl = (int32_t)((uint32_t)ax << 16), xr = xl;
    int32_t sl = left_b ? fba : fca, sr = left_b ? fca : fba;
    int x = ax; /* the column POS is for */
    int y = ay;
    uint8_t *line = t->screen + y * t->stride;
    const uint8_t *fade = t->fade;

    for (int part = 0; part < 2; part++) {
        int end = part ? cy : by;
        if (part) {
            if (left_b) {
                const int32_t f = recip(hbc);
                sl = fcb;
                vstep = acc_step(mul_step(pu[c] - pu[b], f), mul_step(pv[c] - pv[b], f), mul_step(p->s[c] - p->s[b], f));
                pos = acc_start(pu[b], pv[b], p->s[b]);
                x = bx;
                xl = (int32_t)((uint32_t)bx << 16);
            } else {
                sr = fcb;
                xr = (int32_t)((uint32_t)bx << 16);
            }
            /* (Y where the first part ended: BY, or the window's end) */
            if (y != by) {
                line += (by - y) * t->stride;
                y = by;
            }
        }
        if (end > win_h)
            end = win_h;
        if (y >= end) {
            if (y >= win_h)
                return;
            continue;
        }
        if (y < 0) {
            /* above the window */
            int n = (end < 0 ? end : 0) - y;
            acc_mla(&pos, &vstep, n);
            x -= xl >> 16;
            xl += sl * n;
            xr += sr * n;
            x += xl >> 16;
            line += t->stride * n;
            y += n;
        }
        for (; y < end; y++, line += t->stride) {
            if (rows >> (y & 3) & 1) {
                int l = xl >> 16, r = xr >> 16;
                if (clipped) {
                    if (l < 0)
                        l = 0;
                    if (r > win_w)
                        r = win_w;
                    if (r > l) {
                        acc_t q = pos;
                        acc_mla(&q, &hstep, l - x);
                        span(line + l, r - l, q.w12, pstep, tex, fade);
                    }
                } else if (r > l) {
                    span(line + l, r - l, pos.w12, pstep, tex, fade);
                }
            }
            acc_add(&pos, &vstep);
            x -= xl >> 16;
            xl += sl;
            xr += sr;
            x += xl >> 16;
        }
    }
}
