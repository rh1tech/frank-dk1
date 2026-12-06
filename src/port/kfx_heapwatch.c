/*
 * frank-dk1 — the heap watched (link: --wrap=_malloc_r and the others):
 * the blocks of 16 KB and more that are live, and every allocation that
 * fails, with the heap's state. "~C allocs~" lists them.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <reent.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "frank/platform.h"
#include "pico/stdlib.h"

#define BIG (16 * 1024)
#define SLOTS 64

void *__real__malloc_r(struct _reent *r, size_t n);
void *__real__calloc_r(struct _reent *r, size_t a, size_t b);
void *__real__realloc_r(struct _reent *r, void *p, size_t n);
void __real__free_r(struct _reent *r, void *p);

static struct {
    void *p;
    uint32_t size;
    uint32_t caller;
} live[SLOTS];
static uint32_t fails;

static void add(void *p, size_t n, void *caller)
{
    if (!p || n < BIG)
        return;
    for (int i = 0; i < SLOTS; i++)
        if (!live[i].p) {
            live[i].p = p;
            live[i].size = (uint32_t)n;
            live[i].caller = (uint32_t)(uintptr_t)caller;
            return;
        }
}

static void drop(void *p)
{
    if (!p)
        return;
    for (int i = 0; i < SLOTS; i++)
        if (live[i].p == p) {
            live[i].p = NULL;
            return;
        }
}

static void failed(size_t n, void *caller)
{
    fails++;
    printf("heapwatch: %u bytes failed (caller 0x%08lx)\n", (unsigned)n, (unsigned long)(uintptr_t)caller);
    frank_heap_report();
    static int shown;
    extern int kfx_game_mode;
    if (kfx_game_mode && n < 100000 && shown++ < 1) {
        for (int i = 0; i < SLOTS; i++)
            if (live[i].p)
                printf("  live %7lu B at %p\n", (unsigned long)live[i].size, live[i].p);
    }
    fflush(stdout);
    sleep_ms(50); /* out on the USB before a crash that may follow */
}

/* the code addresses on the stack above a big allocation: its callers */
static void __attribute__((noinline)) callers(size_t n)
{
    uint32_t marker;
    const uint32_t *sp = &marker;
    printf("heapwatch: %u bytes, stack:", (unsigned)n);
    int found = 0;
    for (int i = 0; i < 256 && found < 10; i++) {
        uint32_t v = sp[i];
        if ((v & 1) && v >= 0x10000000u && v < 0x10400000u) {
            printf(" %08lx", (unsigned long)(v - 1));
            found++;
        }
    }
    printf("\n");
}

void *__wrap__malloc_r(struct _reent *r, size_t n)
{
    if (n >= 200000 && n < 400000)
        callers(n);
    void *p = __real__malloc_r(r, n);
    if (!p && n)
        failed(n, __builtin_return_address(0));
    add(p, n, __builtin_return_address(0));
    return p;
}

void *__wrap__calloc_r(struct _reent *r, size_t a, size_t b)
{
    if (a * b >= 200000 && a * b < 400000)
        callers(a * b);
    void *p = __real__calloc_r(r, a, b);
    if (!p && a * b)
        failed(a * b, __builtin_return_address(0));
    add(p, a * b, __builtin_return_address(0));
    return p;
}

void *__wrap__realloc_r(struct _reent *r, void *old, size_t n)
{
    void *p = __real__realloc_r(r, old, n);
    if (!p && n) {
        failed(n, __builtin_return_address(0));
        return p;
    }
    if (p != old || n >= BIG) {
        drop(old);
        add(p, n, __builtin_return_address(0));
    }
    return p;
}

void __wrap__free_r(struct _reent *r, void *p)
{
    drop(p);
    __real__free_r(r, p);
}

void kfx_heapwatch_report(void)
{
    uint32_t total = 0;
    for (int i = 0; i < SLOTS; i++)
        if (live[i].p) {
            printf("  %7lu B at %p (caller 0x%08lx)\n", (unsigned long)live[i].size, live[i].p,
                   (unsigned long)live[i].caller);
            total += live[i].size;
        }
    printf("heapwatch: %lu KB in big blocks, %lu failed allocations\n", (unsigned long)(total >> 10),
           (unsigned long)fails);
    frank_heap_report();
}
