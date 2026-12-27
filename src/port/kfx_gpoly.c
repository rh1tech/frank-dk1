/*
 * frank-dk1 — the view's textured triangles, on both cores.
 *
 * Core 0 walks the engine's draw list and queues the triangles; core 1 draws
 * them as they come, and core 0 with it whenever it must wait (the queue
 * full, or a sprite next: kfx_gpoly_flush). The picture's rows are in two
 * sets, even and odd; within a set the triangles stay in order, and a set is
 * one core's at a time.
 *
 * The tiles are in the flash (kfx_flash.c), and a texture's column of pixels
 * is a new cache line each time: the ones in use are kept in SRAM, laid out
 * as there (256 wide), eight to a sheet of 8 KB.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "kfx_gpoly.h"

#include <stdio.h>
#include <string.h>

#include "hardware/sync.h"
#include "pico.h"

#define KGP_CODE(name) __time_critical_func(name)
#define KGP_DATA __attribute__((section(".time_critical.kgp_corners"))) /* SRAM */
#define KGP_INLINE static inline __attribute__((always_inline))
#include "kfx_gpoly_draw.h"

#define QUEUE 128 /* triangles; a power of two */
#define BATCH 8   /* drawn between two looks at the sound (core 1) */
#define SHEET 8192
#define SHEETS 5
#define TILES (SHEETS * 8)
#ifndef OWN_SHEETS
#define OWN_SHEETS 2 /* (Z0: 1, CMakeLists.txt) */
#endif
#define HASH 128

static uint8_t own_sheets[OWN_SHEETS * SHEET] __attribute__((section(".sram_bss.kgp_sheets"), aligned(4)));
static struct {
    const kgp_tri_t *t;
    const uint8_t *tile;
} queue[QUEUE];
static kgp_tri_uv_t tris[QUEUE];      /* the ones of kfx_gpoly_next */
static kgp_target_t target;
static volatile uint32_t head;      /* queued */
static volatile uint32_t done[2];   /* drawn, of each set of rows */
static uint8_t busy[2];
bool kfx_gpoly_open;

typedef struct {
    const uint8_t *tile;    /* NULL: free */
    uint8_t *mem;
    uint32_t last;          /* the queue's count after its last triangle */
    uint32_t used;          /* a clock for the oldest */
} slot_t;
static slot_t slots[TILES];
static uint8_t hash[HASH];  /* slot + 1, by the tile's address */
static int nslots, hand;
uint32_t kgp_hits, kgp_misses, kgp_direct, kgp_flushes, kgp_tris;

static void slots_from(int n, uint8_t *mem, uint32_t size)
{
    for (; size >= SHEET && n + 8 <= TILES; mem += SHEET, size -= SHEET)
        for (int i = 0; i < 8; i++)
            slots[n++].mem = mem + 32 * i;
    nslots = n;
}

void kfx_gpoly_cache_forget(void)
{
    kfx_gpoly_flush();
    for (int i = 0; i < TILES; i++)
        slots[i].tile = NULL;
    memset(hash, 0, sizeof(hash));
}

void kfx_gpoly_cache_mem(uint8_t *mem, uint32_t size)
{
    kfx_gpoly_cache_forget();
    slots_from(0, own_sheets, sizeof(own_sheets));
    if (mem)
        slots_from(nslots, mem, size);
}

/* some triangles of one set of rows drawn; false: none to draw now */
static bool __time_critical_func(work)(int first)
{
    for (int k = 0; k < 2; k++) {
        int g = first ^ k;
        if (done[g] == head || __atomic_exchange_n(&busy[g], 1, __ATOMIC_ACQUIRE))
            continue;
        uint32_t i = done[g], end = head;
        __dmb();
        bool any = i != end;
        if (end - i > BATCH)
            end = i + BATCH;
        for (; i != end; i++)
            kgp_draw(&target, queue[i & (QUEUE - 1)].t, queue[i & (QUEUE - 1)].tile, g ? 0xA : 0x5);
        __dmb();
        done[g] = i;
        __atomic_store_n(&busy[g], 0, __ATOMIC_RELEASE);
        if (any)
            return true;
    }
    return false;
}

bool __time_critical_func(kfx_gpoly_core1)(void) { return work(0); }

void __time_critical_func(kfx_gpoly_flush)(void)
{
    if (done[0] == head && done[1] == head)
        return;
    kgp_flushes++;
    __sev();
    while (done[0] != head || done[1] != head)
        work(1);
    __dmb();
}

void kfx_gpoly_begin(uint8_t *screen, const uint8_t *fade, int stride, int win_w, int win_h)
{
    kfx_gpoly_flush();
    if (!nslots)
        kfx_gpoly_cache_mem(NULL, 0);
    target = (kgp_target_t){screen, fade, stride, win_w, win_h};
    kfx_gpoly_open = true;
}

void kfx_gpoly_end(void)
{
    kfx_gpoly_flush();
    kfx_gpoly_open = false;
}

static inline void room(void)
{
    while (head - done[0] >= QUEUE || head - done[1] >= QUEUE)
        work(1);
}

kgp_tri_uv_t *__time_critical_func(kfx_gpoly_next)(void)
{
    room();
    return &tris[head & (QUEUE - 1)];
}

/* the tile's copy in SRAM; itself if there is no room */
static const uint8_t *__time_critical_func(cached)(const uint8_t *tile)
{
    if ((uintptr_t)tile >= 0x20000000u)
        return tile;
    const uint32_t a = (uint32_t)(uintptr_t)tile;
    const unsigned h = ((a >> 5) ^ (a >> 11)) & (HASH - 1);
    slot_t *s;
    if (hash[h] && (s = &slots[hash[h] - 1])->tile == tile) {
        kgp_hits++;
        s->last = head + 1;
        s->used = 1;
        return s->mem;
    }
    for (int i = 0; i < nslots; i++)
        if (slots[i].tile == tile) {
            hash[h] = (uint8_t)(i + 1);
            kgp_hits++;
            slots[i].last = head + 1;
            slots[i].used = 1;
            return slots[i].mem;
        }
    /* the clock's hand: past the ones used since it came by, and the ones
     * the queue still needs */
    const uint32_t d0 = done[0], d1 = done[1];
    for (int n = 0; n < nslots * 2; n++) {
        s = &slots[hand];
        if (++hand >= nslots)
            hand = 0;
        if (s->used) {
            s->used = 0;
            continue;
        }
        if (s->tile && ((int32_t)(s->last - d0) > 0 || (int32_t)(s->last - d1) > 0))
            continue;
        kgp_misses++;
        s->tile = tile;
        s->last = head + 1;
        s->used = 1;
        hash[h] = (uint8_t)((s - slots) + 1);
        uint8_t *m = s->mem;
        for (int y = 0; y < 32; y++) {
            const uint32_t *p = (const uint32_t *)(tile + 256 * y);
            uint32_t *q = (uint32_t *)(m + 256 * y);
            q[0] = p[0]; q[1] = p[1]; q[2] = p[2]; q[3] = p[3];
            q[4] = p[4]; q[5] = p[5]; q[6] = p[6]; q[7] = p[7];
        }
        return m;
    }
    kgp_direct++;
    return tile;
}

static inline void add(const kgp_tri_t *t, const uint8_t *tile)
{
    kgp_tris++;
    queue[head & (QUEUE - 1)].tile = cached(tile);
    queue[head & (QUEUE - 1)].t = t;
    __dmb();
    head = head + 1;
    __sev();
}

void __time_critical_func(kfx_gpoly_commit)(const uint8_t *tile) { add(&tris[head & (QUEUE - 1)].t, tile); }

void __time_critical_func(kfx_gpoly_add)(const kgp_tri_t *t, const uint8_t *tile)
{
    room();
    add(t, tile);
}
