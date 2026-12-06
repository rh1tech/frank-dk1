/*
 * frank-dk1 — the creature sprites' frames, kept in a bounded cache.
 *
 * Upstream reads each frame of creature.jty (13 MB) from the file the first
 * time it is drawn and keeps it for good (he_alloc). Here, when the file is
 * not mirrored in the flash, a frame's memory comes from a budget of
 * KFX_SPRCACHE_BUDGET bytes; over it, the frames used longest ago are freed
 * (their handle NULL: the engine reads them again when it draws them next).
 * A frame used in the frame being drawn is never freed: the engine loads all
 * of a sprite's frames, then draws one (heap_manage_keepersprite).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "kfx_sprcache.h"

#ifndef KFX_SPRCACHE_BUDGET
#define KFX_SPRCACHE_BUDGET (640 * 1024)
#endif
#define FRAMES 9149 /* KEEPSPRITE_LENGTH */

extern unsigned char *sprite_heap_handle[]; /* engine_render.c (TbSpriteData) */

uint32_t kfx_render_frame; /* advanced per frame shown (fsdl2.c) */

static uint32_t stamp[FRAMES] __attribute__((section(".psram_bss")));
static uint32_t size_of[FRAMES] __attribute__((section(".psram_bss")));
static uint16_t loaded[FRAMES] __attribute__((section(".psram_bss")));
static int nloaded;
static uint32_t total, loads, evictions;

static int evict_oldest(void)
{
    int best = -1;
    uint32_t oldest = 0;
    for (int i = 0; i < nloaded; i++) {
        uint32_t s = stamp[loaded[i]];
        if (s == kfx_render_frame)
            continue;
        if (best < 0 || (uint32_t)(kfx_render_frame - s) > oldest) {
            best = i;
            oldest = kfx_render_frame - s;
        }
    }
    if (best < 0)
        return 0;
    unsigned idx = loaded[best];
    free(sprite_heap_handle[idx]);
    sprite_heap_handle[idx] = NULL;
    total -= size_of[idx];
    size_of[idx] = 0;
    loaded[best] = loaded[--nloaded];
    evictions++;
    return 1;
}

void *kfx_sprcache_alloc(unsigned idx, size_t n)
{
    if (idx >= FRAMES)
        return NULL;
    while (total + n > KFX_SPRCACHE_BUDGET && evict_oldest())
        ;
    void *p = malloc(n);
    while (!p && evict_oldest())
        p = malloc(n);
    if (!p)
        return NULL;
    stamp[idx] = kfx_render_frame;
    size_of[idx] = (uint32_t)n;
    loaded[nloaded++] = (uint16_t)idx;
    total += (uint32_t)n;
    loads++;
    return p;
}

/* a frame given back at once (its read failed): freed, its handle NULL */
void kfx_sprcache_drop(unsigned idx)
{
    if (idx >= FRAMES)
        return;
    for (int i = 0; i < nloaded; i++)
        if (loaded[i] == idx) {
            free(sprite_heap_handle[idx]);
            sprite_heap_handle[idx] = NULL;
            total -= size_of[idx];
            size_of[idx] = 0;
            loaded[i] = loaded[--nloaded];
            return;
        }
}

void kfx_sprcache_touch(unsigned idx)
{
    if (idx < FRAMES)
        stamp[idx] = kfx_render_frame;
}

void kfx_sprcache_report(void)
{
    printf("sprites: %d frames, %lu KB of %u, %lu loaded, %lu freed\n", nloaded, (unsigned long)(total >> 10),
           (unsigned)(KFX_SPRCACHE_BUDGET >> 10), (unsigned long)loads, (unsigned long)evictions);
}
