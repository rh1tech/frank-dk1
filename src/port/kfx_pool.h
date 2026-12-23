/*
 * frank-dk1 — one block of PSRAM for what never lives at the same time: the
 * renderer's poly_pool (a frame's drawing list), the engine's big_scratch,
 * the TOML reader's blocks while a level loads (kfx_dom_alloc.c), and the
 * firmware's menus over the paused game (kfx_ui.h).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#define KFX_POOL_POLY (256 * 1024)
#define KFX_POOL_SIZE (2 * KFX_POOL_POLY + 512)   /* 640x480 + 640x240 + 320x200 */

#ifdef __cplusplus
extern "C" {
#endif
extern unsigned char kfx_pool[KFX_POOL_SIZE];     /* kfx_ui_hal.c */
#ifdef __cplusplus
}
#endif
