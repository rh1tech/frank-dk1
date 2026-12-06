/*
 * frank-dk1 — the creature sprites' frames in a bounded cache (kfx_sprcache.c).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

extern uint32_t kfx_render_frame;

/* memory for frame idx (n bytes), older frames freed to make room */
void *kfx_sprcache_alloc(unsigned idx, size_t n);
/* frame idx used now: not freed while this frame is drawn */
void kfx_sprcache_touch(unsigned idx);
void kfx_sprcache_drop(unsigned idx); /* given back at once (a failed read) */
void kfx_sprcache_report(void);

#ifdef __cplusplus
}
#endif
