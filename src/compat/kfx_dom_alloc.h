/*
 * frank-dk1 — included first in the TOML/JSON reader's sources: their
 * memory from src/port/kfx_dom_alloc.c, apart from the game's heap.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef FRANK_DK1_DOM_ALLOC_H
#define FRANK_DK1_DOM_ALLOC_H
#include <stdlib.h>
#include <string.h>
void *kfx_dom_malloc(size_t n);
void *kfx_dom_calloc(size_t a, size_t n);
void *kfx_dom_realloc(void *p, size_t n);
void kfx_dom_free(void *p);
#define malloc kfx_dom_malloc
#define calloc kfx_dom_calloc
#define realloc kfx_dom_realloc
#define free kfx_dom_free
#endif
