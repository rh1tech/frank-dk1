/*
 * frank-dk1 — the picture (kfx_video.h). The line callback runs in the HSTX
 * DMA IRQ on core 1: it turns the source row of the next output line into
 * BGR555 through the palette, in one of a few line buffers. Everything it
 * touches is in SRAM, except a 640x480 frame (the menus), which is in PSRAM:
 * its odd rows read ahead by core 1's main loop (kv_poll), past the XIP
 * cache: such a frame is written through the uncached alias (kv_uncached).
 *
 * The Waveshare PiZero (Z0), whose HDMI pins the HSTX does not reach: the PIO
 * driver (hdmi_pio.c) in its 640x480 mode takes the rows as palette indices
 * and turns them into TMDS symbols itself (on_row); no scan lines there.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "kfx_video.h"

#include "hardware/dma.h"
#include "hardware/sync.h"
#include <stdio.h>
#include "pico/stdlib.h"
#include "frank/video.h"
#if KV_PIO
#include "hdmi_pio.h"
#else
#include "psx_video.h"
#endif

#define NSLOT 4 /* line buffers: the DMA reads one up to two lines after the callback */

#if KV_PIO
static uint8_t src_rgb[256][3] __attribute__((section(".psram_bss.kv"))); /* the source's palette, while the overlay's is shown */
#else
static uint16_t pal[2][256] __attribute__((aligned(4)));
static uint16_t pal_dim[256] __attribute__((aligned(4))); /* the scan lines' */
static volatile int scan_level;
static uint32_t line_buf[NSLOT][KV_OUT_W / 2];
static uint32_t black_line[KV_OUT_W / 2];

static volatile int pal_front;
static volatile int pal_pending = -1;
#endif
static volatile uint32_t frames;

/* the source: latched at vsync, so a frame is all of one source */
typedef struct {
    const uint8_t *frame;
    int w, h, top; /* top: the first output line showing row 0 */
    int dbl;       /* each row on two lines (a 640-wide frame of up to 240 rows) */
    const uint8_t *odd; /* 640 wide: the odd rows from here (PSRAM), the even from frame */
} source_t;
static source_t src_cur;
static volatile source_t src_next;
static volatile bool src_pending;
static volatile uint32_t hold_req, hold_ack;

/* The overlay (kv_show_overlay): a 320x240 SRAM frame with its own palette
 * shown instead of the source, whatever that is; the progress screen while
 * the flash is written, when the PSRAM cannot be read. */
static const uint8_t *volatile overlay;
static volatile bool overlay_off; /* off from the next frame */
#if !KV_PIO
static uint16_t pal_ovr[256] __attribute__((aligned(4)));
#endif

/* The odd rows of a split frame (kv_set_source_split), in PSRAM: core 1
 * reads them into a ring of rows ahead of the beam, outside the IRQ
 * (kv_poll, its main loop: the line IRQ only converts them). Ways that lost
 * to core 0: a DMA reading the PSRAM stalls the DMA's bus master and the
 * HSTX's channels with it (the sink lost the picture); the XIP stream engine
 * only reads when the QSPI bus is idle, which in the menus (14 frames a
 * second, all PSRAM and flash) it never is; reads within the IRQ's 32 us a
 * line got 60% of each row. The CPU's reads take turns with core 0's. A row
 * not read when shown shows the even row above. */
#define ORING 4
static uint32_t oring[ORING][KV_OUT_W / 4] __attribute__((aligned(4)));
static volatile uint32_t ogen;          /* the frame's generation (the IRQ: +1 a frame) */
static volatile uint32_t oshown;        /* the odd rows the IRQ has shown this frame */
static volatile uint32_t oready;        /* the odd rows read this frame (kv_poll) */
static volatile uint32_t oready_gen;    /* the generation oready counts for */
static volatile bool ofilling;          /* kv_poll reading the PSRAM now */
static volatile const uint8_t *oodd;    /* the frame's odd rows (NULL: none) */
static volatile uint32_t oph;           /* and their number */
static volatile uint32_t stream_late;    /* odd rows shown not read */
static volatile uint32_t stream_missing; /* (their words: all) */

/* the pointer (kv_cursor_*) */
typedef struct {
    uint8_t px[KV_CURSOR_MAX];
    int w, h;
    uint8_t key;
} cursor_t;
static cursor_t cur[2];                 /* one shown, the other to change */
static volatile int cur_i;              /* the one for the next frame */
static volatile uint32_t cur_at;        /* x and y, 16 bits each, signed: written at once */
static volatile bool cur_on;
static volatile uint32_t cur_moves;     /* frames that show it at a new place */
static volatile int cl_i;               /* as this frame shows it (w 0: not) */
static int cl_x, cl_y, cl_w, cl_h;

uint8_t *kv_cursor_begin(int w, int h)
{
    if (w <= 0 || h <= 0 || w * h > KV_CURSOR_MAX)
        return NULL;
    cur_i = cl_i; /* the next frame's as this one's, while the other is written */
    __dmb();
    return cur[cl_i ^ 1].px;
}
void kv_cursor_end(int w, int h, uint8_t key)
{
    const int i = cur_i ^ 1;
    cur[i].w = w;
    cur[i].h = h;
    cur[i].key = key;
    __dmb();
    cur_i = i;
}
void kv_cursor_move(int x, int y) { cur_at = (uint32_t)(uint16_t)x | (uint32_t)(uint16_t)y << 16; }
void kv_cursor_show(bool on) { cur_on = on; }
uint32_t kv_cursor_moves(void) { return cur_moves; }

/* at the vsync */
static inline void cursor_latch(void)
{
    const uint32_t at = cur_at;
    static uint32_t was;
    if (at != was)
        cur_moves = cur_moves + 1;
    was = at;
    cl_x = (int16_t)at;
    cl_y = (int16_t)(at >> 16);
    cl_i = cur_i;
    cl_h = cur[cl_i].h;
    cl_w = cur_on ? cur[cl_i].w : 0;
}

static inline bool in_psram(const uint8_t *p) { return (uintptr_t)p >= 0x11000000u && (uintptr_t)p < 0x12000000u; }

/* core 1's main loop: odd rows read ahead, as far as the ring allows */
void __not_in_flash_func(kv_poll)(void)
{
    for (;;) {
        ofilling = true;
        __dmb();
        const uint8_t *odd = (const uint8_t *)oodd;
        uint32_t gen = ogen, ph = oph;
        if (hold_req || !odd) {
            ofilling = false;
            return;
        }
        uint32_t r = oready_gen == gen ? oready : 0;
        if (r >= ph || r >= oshown + ORING) {
            ofilling = false;
            return;
        }
        const volatile uint32_t *src = (const volatile uint32_t *)((uintptr_t)(odd + r * KV_OUT_W) + 0x04000000u);
        uint32_t *dst = oring[r % ORING];
        bool cut = false;
        for (int i = 0; i < KV_OUT_W / 4; i += 8) {
            if (hold_req || ogen != gen) {
                cut = true;
                break;
            }
            uint32_t a = src[i], b = src[i + 1], c = src[i + 2], d = src[i + 3];
            uint32_t e = src[i + 4], f = src[i + 5], g = src[i + 6], h = src[i + 7];
            dst[i] = a; dst[i + 1] = b; dst[i + 2] = c; dst[i + 3] = d;
            dst[i + 4] = e; dst[i + 5] = f; dst[i + 6] = g; dst[i + 7] = h;
        }
        ofilling = false;
        if (cut)
            continue; /* the frame changed, or the flash: look again */
        __dmb();
        oready = r + 1;
        oready_gen = gen;
    }
}

#if !KV_PIO
static inline void __not_in_flash_func(to_rgb)(uint32_t *dst, const uint32_t *src, int n4, const uint16_t *p)
{
    for (int i = 0; i < n4; i++) {
        uint32_t v = src[i];
        dst[2 * i] = p[v & 0xff] | (uint32_t)p[(v >> 8) & 0xff] << 16;
        dst[2 * i + 1] = p[(v >> 16) & 0xff] | (uint32_t)p[v >> 24] << 16;
    }
}
/* the pointer's row over a source row's colours */
static inline void __not_in_flash_func(cursor_over)(uint32_t *line, int row, int width, const uint16_t *p)
{
    const int y = row - cl_y;
    if (!cl_w || (unsigned)y >= (unsigned)cl_h)
        return;
    const uint8_t *s = cur[cl_i].px + y * cl_w, key = cur[cl_i].key;
    uint16_t *d = (uint16_t *)line;
    int i = cl_x < 0 ? -cl_x : 0, n = width - cl_x < cl_w ? width - cl_x : cl_w;
    for (; i < n; i++)
        if (s[i] != key)
            d[cl_x + i] = p[s[i]];
}
#endif

static void __not_in_flash_func(on_vsync)(void)
{
#if !KV_PIO
    if (pal_pending >= 0) {
        pal_front = pal_pending;
        pal_pending = -1;
    }
#endif
    if (overlay_off) {
        overlay = NULL;
        overlay_off = false;
    }
    if (src_pending) {
        src_cur.frame = src_next.frame;
        src_cur.w = src_next.w;
        src_cur.h = src_next.h;
        src_cur.top = src_next.top;
        src_cur.dbl = src_next.dbl;
        src_cur.odd = src_next.odd;
        oodd = src_cur.odd;
        oph = (uint32_t)src_cur.h >> 1;
        oshown = 0;
        ogen = ogen + 1;
        src_pending = false;
    }
    cursor_latch();
    frames++;
}

#if KV_PIO
/* a 320-wide row, each pixel twice (the driver has read it by the return:
 * one buffer is enough, and the row's second line finds it made) */
static const uint8_t *__not_in_flash_func(twice)(const uint8_t *row, bool again)
{
    static uint32_t wide[KV_OUT_W / 4];
    const uint32_t *s = (const uint32_t *)row;
    if (!again)
        for (int i = 0; i < 320 / 4; i++) {
            const uint32_t v = s[i];
            wide[2 * i] = (v & 0xff) * 0x101u | (v >> 8 & 0xff) * 0x1010000u;
            wide[2 * i + 1] = (v >> 16 & 0xff) * 0x101u | (v >> 24) * 0x1010000u;
        }
    return (const uint8_t *)wide;
}

/* the row with the pointer over it, in a buffer of its own (two in turn: the
 * driver may still read the last) */
static const uint8_t *__not_in_flash_func(with_cursor)(const uint8_t *line, int row, int scale)
{
    static uint32_t buf[2][KV_OUT_W / 4];
    static int turn;
    const int y = row - cl_y;
    if (!cl_w || (unsigned)y >= (unsigned)cl_h)
        return line;
    uint32_t *b = buf[turn ^= 1];
    const uint32_t *src = (const uint32_t *)line;
    for (int i = 0; i < KV_OUT_W / 4; i++)
        b[i] = src[i];
    const uint8_t *s = cur[cl_i].px + y * cl_w, key = cur[cl_i].key;
    uint8_t *d = (uint8_t *)b;
    const int width = KV_OUT_W / scale;
    int i = cl_x < 0 ? -cl_x : 0, n = width - cl_x < cl_w ? width - cl_x : cl_w;
    for (; i < n; i++)
        if (s[i] != key)
            for (int k = 0; k < scale; k++)
                d[(cl_x + i) * scale + k] = s[i];
    return (const uint8_t *)b;
}

/* the same choices as on_line's (the HSTX) below; NULL: black */
static const uint8_t *__not_in_flash_func(on_row)(uint32_t out_line)
{
    const source_t *s = &src_cur;
    const uint32_t hold = hold_req;
    hold_ack = hold;
    const uint8_t *ovr = overlay;
    if (ovr)
        return twice(ovr + (out_line >> 1) * 320, out_line & 1);
    const uint32_t row = out_line - (uint32_t)s->top;
    if (hold && s->odd && s->w == KV_OUT_W && row < (uint32_t)s->h)
        return with_cursor(s->frame + (row >> 1) * KV_OUT_W, (int)row, 1); /* the PSRAM unreadable: the even rows on both lines */
    if (!s->frame || (hold && in_psram(s->frame)))
        return NULL;
    if (s->w != KV_OUT_W || s->dbl) {
        if (row >= (uint32_t)s->h * 2)
            return NULL;
        return s->dbl ? with_cursor(s->frame + (row >> 1) * KV_OUT_W, (int)row, 1)
                      : with_cursor(twice(s->frame + (row >> 1) * 320, row & 1), (int)(row >> 1), 2);
    }
    if (row >= (uint32_t)s->h)
        return NULL;
    if (!s->odd)
        return with_cursor(s->frame + row * KV_OUT_W, (int)row, 1);
    const uint32_t prow = row >> 1;
    const uint8_t *src = s->frame + prow * KV_OUT_W; /* the even row */
    if (row & 1) {
        if (oready_gen == ogen && prow < oready)
            src = (const uint8_t *)oring[prow % ORING];
        else {
            stream_late++; /* not read yet: the even row above again */
            stream_missing += KV_OUT_W / 4;
        }
        /* The driver reads the row after this returns, so its place in the
         * ring is given back a row late: at the next odd one (the last: at
         * the blank, on_row_vsync) */
        oshown = prow;
    }
    return with_cursor(src, (int)row, 1);
}
static void __not_in_flash_func(on_row_vsync)(void)
{
    if (src_cur.odd) {
        oshown = 0; /* the next frame's rows from now on */
        ogen = ogen + 1;
    }
    on_vsync();
}

/* the driver's memory for 640x480 */
void *frank_video_hires_memory(size_t n)
{
    static uint8_t mem[27168] __attribute__((aligned(16)));
    return n <= sizeof(mem) ? mem : NULL;
}
#else
static void __not_in_flash_func(on_line)(uint32_t out_line, psxv_line_t *line)
{
    const source_t *s = &src_cur;
    const uint16_t *p = pal[pal_front];
    uint32_t *dst = line_buf[out_line & (NSLOT - 1)];
    const uint32_t hold = hold_req;
    hold_ack = hold;
    const uint8_t *ovr = overlay;
    if (ovr) {
        /* 320x240, each pixel 2x2 */
        uint32_t *pair = line_buf[(out_line >> 1) & (NSLOT - 1)];
        if (!(out_line & 1))
            to_rgb(pair, (const uint32_t *)(ovr + (out_line >> 1) * 320), 320 / 4, pal_ovr);
        line->pixels = (const uint16_t *)pair;
        line->mode = PSXV_LINE_DOUBLE;
        return;
    }
    if (hold && s->odd && s->w == KV_OUT_W) {
        /* the PSRAM unreadable: the even rows (SRAM) on both lines */
        uint32_t row = out_line - (uint32_t)s->top;
        if (row < (uint32_t)s->h) {
            to_rgb(dst, (const uint32_t *)(s->frame + (row >> 1) * KV_OUT_W), KV_OUT_W / 4, p);
            cursor_over(dst, (int)row, KV_OUT_W, p);
            line->pixels = (const uint16_t *)dst;
            line->mode = PSXV_LINE_NATIVE;
            return;
        }
    }
    if (!s->frame || (hold && in_psram(s->frame))) {
        line->pixels = (const uint16_t *)black_line;
        line->mode = PSXV_LINE_NATIVE;
        return;
    }
    if (s->w == KV_OUT_W) {
        uint32_t row = out_line - (uint32_t)s->top;
        if (s->dbl) {
            /* a row on two lines: the second reuses the first's buffer */
            if (row >= (uint32_t)s->h * 2) {
                line->pixels = (const uint16_t *)black_line;
                line->mode = PSXV_LINE_NATIVE;
                return;
            }
            uint32_t *pair = line_buf[(out_line >> 1) & (NSLOT - 1)];
            if (!(row & 1)) {
                const uint32_t *src = (const uint32_t *)(s->frame + (row >> 1) * KV_OUT_W);
                for (int i = 0; i < KV_OUT_W / 4; i++) {
                    uint32_t v = src[i];
                    pair[2 * i] = p[v & 0xff] | (uint32_t)p[(v >> 8) & 0xff] << 16;
                    pair[2 * i + 1] = p[(v >> 16) & 0xff] | (uint32_t)p[v >> 24] << 16;
                }
                cursor_over(pair, (int)row, KV_OUT_W, p); /* (its even rows: the frame is 480 high) */
            }
            line->pixels = (const uint16_t *)pair;
            line->mode = PSXV_LINE_NATIVE;
            return;
        }
        if (row >= (uint32_t)s->h) {
            line->pixels = (const uint16_t *)black_line;
            line->mode = PSXV_LINE_NATIVE;
            return;
        }
        const uint32_t *src = (const uint32_t *)(s->frame + row * KV_OUT_W);
        if (s->odd) {
            const uint32_t prow = row >> 1;
            const uint32_t *src = (const uint32_t *)(s->frame + prow * KV_OUT_W); /* the even row */
            if (row & 1) {
                if (oready_gen == ogen && prow < oready)
                    src = oring[prow % ORING];
                else {
                    stream_late++; /* not read yet: the even row above again */
                    stream_missing += KV_OUT_W / 4;
                }
                if (row + 2 < (uint32_t)s->h) {
                    oshown = prow + 1;
                } else {
                    /* the last: the next frame's rows from now on */
                    oshown = 0;
                    ogen = ogen + 1;
                }
            }
            to_rgb(dst, src, KV_OUT_W / 4, p);
            cursor_over(dst, (int)row, KV_OUT_W, p);
            line->pixels = (const uint16_t *)dst;
            line->mode = PSXV_LINE_NATIVE;
            return;
        }
        to_rgb(dst, src, KV_OUT_W / 4, p);
        cursor_over(dst, (int)row, KV_OUT_W, p);
        line->pixels = (const uint16_t *)dst;
        line->mode = PSXV_LINE_NATIVE;
        return;
    }
    /* 320 wide: each pixel twice across (the HSTX's doubled mode), each row
     * on two lines; the second line of a pair reuses the first's buffer */
    uint32_t row2 = out_line - (uint32_t)s->top;
    if (row2 >= (uint32_t)s->h * 2) {
        line->pixels = (const uint16_t *)black_line;
        line->mode = PSXV_LINE_NATIVE;
        return;
    }
    if (scan_level) {
        /* the second line of each row darker: every line its own buffer */
        const uint32_t *src = (const uint32_t *)(s->frame + (row2 >> 1) * 320);
        to_rgb(dst, src, 320 / 4, row2 & 1 ? pal_dim : p);
        cursor_over(dst, (int)(row2 >> 1), 320, row2 & 1 ? pal_dim : p);
        line->pixels = (const uint16_t *)dst;
        line->mode = PSXV_LINE_DOUBLE;
        return;
    }
    uint32_t *pair = line_buf[(out_line >> 1) & (NSLOT - 1)];
    if (!(row2 & 1)) {
        const uint32_t *src = (const uint32_t *)(s->frame + (row2 >> 1) * 320);
        for (int i = 0; i < 320 / 4; i++) {
            uint32_t v = src[i];
            pair[2 * i] = p[v & 0xff] | (uint32_t)p[(v >> 8) & 0xff] << 16;
            pair[2 * i + 1] = p[(v >> 16) & 0xff] | (uint32_t)p[v >> 24] << 16;
        }
        cursor_over(pair, (int)(row2 >> 1), 320, p);
    }
    line->pixels = (const uint16_t *)pair;
    line->mode = PSXV_LINE_DOUBLE;
}
#endif

void kv_init(void)
{
    /* frank-sdk's own set-up (640x480, the HDMI audio from frank_audio's
     * ring in the data islands: without it the sink saw no picture), then
     * this file's lines */
    frank_video_init();
#if KV_PIO
    hdmi_pio_set_row_callback(on_row);
    if (!frank_video_set_mode(KV_OUT_W, KV_OUT_H))
        panic("no 640x480");
#else
    psxv_set_line_callback(on_line);
#endif
#if KV_PIO
    psxv_set_vsync_callback(on_row_vsync);
#else
    psxv_set_vsync_callback(on_vsync);
#endif
}


void kv_start(void) { psxv_start(); }

void kv_set_source(const uint8_t *frame, int w, int h)
{
    while (src_pending)
        tight_loop_contents();
    cur_on = false;
    int dbl = w == KV_OUT_W && h <= KV_OUT_H / 2;
    int out_h = (w == KV_OUT_W && !dbl) ? h : h * 2;
    src_next.frame = frame;
    src_next.w = w;
    src_next.h = h;
    src_next.dbl = dbl;
    src_next.odd = NULL;
    src_next.top = out_h < KV_OUT_H ? (KV_OUT_H - out_h) / 2 : 0;
    __dmb();
    src_pending = true;
}

#if KV_PIO
void kv_set_scanlines(int level) { (void)level; }
#else
static void dim(const uint16_t *from)
{
    const uint32_t k = 32u - (uint32_t)scan_level * 3u; /* of 32: down to nearly black */
    for (int i = 0; i < 256; i++) {
        const uint32_t c = from[i];
        pal_dim[i] = (uint16_t)(((c >> 10) * k >> 5) << 10 | ((c >> 5 & 31) * k >> 5) << 5 | (c & 31) * k >> 5);
    }
}

void kv_set_scanlines(int level)
{
    scan_level = level < 0 ? 0 : level > 10 ? 10 : level;
    dim(pal[pal_pending >= 0 ? pal_pending : pal_front]);
}
#endif

void kv_pace(void)
{
    const uint32_t t0 = time_us_32();
    while (oodd && time_us_32() - t0 < 40) {
        const uint32_t r = oready_gen == ogen ? oready : 0, want = oshown + 3;
        if (r >= oph || r >= want)
            return;
        tight_loop_contents();
    }
}

#if KV_PIO
void kv_set_palette(const uint8_t *rgb, int stride)
{
    for (int i = 0; i < 256; i++, rgb += stride)
        src_rgb[i][0] = rgb[0], src_rgb[i][1] = rgb[1], src_rgb[i][2] = rgb[2];
    if (!overlay || overlay_off)
        frank_video_set_palette(&src_rgb[0][0], 3); /* (waits for the blank if one is pending) */
}
#else
void kv_set_palette(const uint8_t *rgb, int stride)
{
    while (pal_pending >= 0)
        tight_loop_contents();
    int n = pal_front ^ 1;
    for (int i = 0; i < 256; i++, rgb += stride)
        pal[n][i] = (uint16_t)((rgb[2] >> 3) << 10 | (rgb[1] >> 3) << 5 | rgb[0] >> 3);
    if (scan_level)
        dim(pal[n]);
    __dmb();
    pal_pending = n;
}
#endif

void __not_in_flash_func(kv_hold_psram)(bool hold)
{
    hold_req = hold ? 1u : 0u;
    if (!hold)
        return;
    __dmb();
    uint32_t t0 = time_us_32();
    while ((hold_ack != 1u || ofilling) && time_us_32() - t0 < 200)
        tight_loop_contents();
}

void kv_set_source_split(const uint8_t *even, const uint8_t *odd, int h)
{
    while (src_pending)
        tight_loop_contents();
    cur_on = false;
    src_next.frame = even;
    src_next.odd = odd;
    src_next.w = KV_OUT_W;
    src_next.h = h;
    src_next.dbl = !odd; /* no odd half: the even rows doubled */
    src_next.top = (KV_OUT_H - h) / 2;
    if (src_next.dbl)
        src_next.h = h / 2;
    __dmb();
    src_pending = true;
}

void kv_show_overlay(const uint8_t *frame, const uint8_t *rgb, int stride)
{
#if KV_PIO
    if (rgb && frame)
        frank_video_set_palette(rgb, stride);
#else
    if (rgb)
        for (int i = 0; i < 256; i++, rgb += stride)
            pal_ovr[i] = (uint16_t)((rgb[2] >> 3) << 10 | (rgb[1] >> 3) << 5 | rgb[0] >> 3);
#endif
    __dmb();
    if (frame) {
        overlay_off = false;
        overlay = frame;
    } else {
#if KV_PIO
        const bool was = overlay && !overlay_off;
#endif
        overlay_off = true; /* at the frame's end, with any new source */
#if KV_PIO
        if (was)
            frank_video_set_palette(&src_rgb[0][0], 3);
#endif
    }
}

bool kv_overlay_shown(void) { return overlay != NULL; }

uint32_t kv_stream_late(void) { return stream_late; }
uint32_t kv_stream_missing(void) { return stream_missing; }

uint8_t *kv_uncached(uint8_t *psram)
{
    return (uint8_t *)((uintptr_t)psram + 0x04000000u); /* 0x11.. -> 0x15..: no cache, no allocation */
}

void kv_get_source(const uint8_t **frame, int *w, int *h)
{
    *frame = src_cur.frame;
    *w = src_cur.w;
    *h = src_cur.h;
}

uint32_t kv_frame_count(void) { return frames; }

void kv_wait_vsync(void)
{
    uint32_t n = frames;
    while (frames == n)
        tight_loop_contents();
}
