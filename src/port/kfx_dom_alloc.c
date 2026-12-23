/*
 * frank-dk1 — the TOML/JSON reader's memory (centijson, centitoml), apart
 * from the game's.
 *
 * A config file's tree is tens of thousands of small blocks, made and freed
 * within its loading. From the common heap they were interleaved with the
 * game's own long-lived small blocks, and left the PSRAM heap in holes: a
 * 130 KB allocation failed with 1.1 MB free. Here they come from blocks of
 * BLOCK bytes, each counting its live allocations; a block goes back to the
 * heap when its last one is freed, so a loaded config leaves nothing behind.
 *
 * The first blocks are in kfx_pool (kfx_pool.h), 512 KB that nothing uses
 * while configs load; none is held there between two of them.
 *
 * Built into the reader with -include kfx_dom_alloc.h (CMakeLists.txt).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define BLOCK (32 * 1024)

typedef struct block {
    uint32_t live;  /* allocations not yet freed */
    uint32_t used;  /* bytes handed out, from data */
    uint32_t cap;
    uint32_t pad;
    uint8_t data[];
} block_t;

typedef struct {
    block_t *b;
    uint32_t size;
} hdr_t;

static block_t *cur;
int kfx_dom_blocks; /* the blocks held from the heap, for the log */

uint32_t kfx_dom_live;        /* allocations not yet freed: 0 whenever the game draws */

#include "kfx_pool.h"
#define poly_pool kfx_pool /* the renderer's part and the engine's scratch, both idle in a load */
#define POOL_BLOCK ((sizeof(block_t) + BLOCK + 15) & ~15u)
#define POOL_BLOCKS ((KFX_POOL_SIZE - 8) / POOL_BLOCK)
static uint32_t pool_taken;

static block_t *block_new(void)
{
    for (uint32_t i = 0; i < POOL_BLOCKS; i++)
        if (!(pool_taken & (1u << i))) {
            pool_taken |= 1u << i;
            return (block_t *)((((uintptr_t)poly_pool + 7) & ~(uintptr_t)7) + i * POOL_BLOCK);
        }
    return malloc(sizeof(block_t) + BLOCK);
}

static void block_free(block_t *b)
{
    const uintptr_t base = ((uintptr_t)poly_pool + 7) & ~(uintptr_t)7;
    if ((uintptr_t)b >= base && (uintptr_t)b < base + POOL_BLOCKS * POOL_BLOCK)
        pool_taken &= ~(1u << (((uintptr_t)b - base) / POOL_BLOCK));
    else
        free(b);
    kfx_dom_blocks--;
}

static void block_put(block_t *b)
{
    if (--b->live == 0 && b != cur)
        block_free(b);
}

void *kfx_dom_malloc(size_t n)
{
    size_t need = (sizeof(hdr_t) + n + 7) & ~(size_t)7;
    if (!cur || cur->used + need > cur->cap) {
        if (need > BLOCK / 4) {
            /* a big one: a block of its own, freed with it */
            block_t *b = malloc(sizeof(block_t) + need);
            if (!b)
                return NULL;
            kfx_dom_blocks++;
            b->live = 0;
            b->used = 0;
            b->cap = (uint32_t)need;
            hdr_t *h = (hdr_t *)b->data;
            h->b = b;
            h->size = (uint32_t)n;
            b->used = (uint32_t)need;
            b->live = 1;
            kfx_dom_live++;
            return h + 1;
        }
        block_t *old = cur;
        cur = block_new();
        if (!cur) {
            cur = old;
            return NULL;
        }
        kfx_dom_blocks++;
        cur->live = 0;
        cur->used = 0;
        cur->cap = BLOCK;
        if (old && old->live == 0)
            block_free(old);
    }
    hdr_t *h = (hdr_t *)(cur->data + cur->used);
    cur->used += (uint32_t)need;
    cur->live++;
    kfx_dom_live++;
    h->b = cur;
    h->size = (uint32_t)n;
    return h + 1;
}

void kfx_dom_free(void *p)
{
    if (!p)
        return;
    hdr_t *h = (hdr_t *)p - 1;
    block_t *b = h->b;
    if (--kfx_dom_live == 0 && b == cur) {
        /* all gone: nothing kept where the renderer draws from */
        block_free(b);
        cur = NULL;
        return;
    }
    if (b == cur && b->live == 1) {
        /* the current block emptied: start it over rather than free it */
        b->live = 0;
        b->used = 0;
        return;
    }
    block_put(b);
    if (!kfx_dom_live && cur) {
        block_free(cur);
        cur = NULL;
    }
}

void *kfx_dom_calloc(size_t a, size_t n)
{
    size_t t = a * n;
    if (n && t / n != a)
        return NULL;
    void *p = kfx_dom_malloc(t);
    if (p)
        memset(p, 0, t);
    return p;
}

void *kfx_dom_realloc(void *p, size_t n)
{
    if (!p)
        return kfx_dom_malloc(n);
    hdr_t *h = (hdr_t *)p - 1;
    if (n <= h->size)
        return p;
    void *q = kfx_dom_malloc(n);
    if (!q)
        return NULL;
    memcpy(q, p, h->size);
    kfx_dom_free(p);
    return q;
}
