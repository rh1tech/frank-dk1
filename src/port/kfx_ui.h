/*
 * frank-dk1 — the firmware's own screens in its flow: welcome, settings,
 * loading, errors, and the menu over the paused game (F12).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "kfx_pool.h"

/* what is where in kfx_pool while a screen is up */
#define KFX_UI_ODD (640 * 480)                    /* its odd rows, as shown */
#define KFX_UI_SHOT (KFX_UI_ODD + 640 * 240)      /* the paused game, 320x200 */
_Static_assert(KFX_UI_SHOT + 320 * 200 <= KFX_POOL_SIZE, "the menus' memory");

void kfx_ui_init(void);
void kfx_ui_inject_init(void);
uint32_t kfx_ui_pads(void);                       /* every pad, and the console's */

/* the welcome screen (NOTICE: a line on it, or NULL), then the loading page,
 * up until the game sets its picture (kfx_ui_handover) */
void kfx_ui_start(const char *notice);
void kfx_ui_handover(void);

/* a page saying what is wrong, until READY() (looked at each second) or a
 * key; then the board restarts */
void kfx_ui_error(const char *title, const char *line1, const char *line2, const char *hint, bool (*ready)(void));

/* after it: keys still held or queued are not the game's */
void kfx_ui_swallow(void);

/* over the game: SHOT is its picture, w x h, in its 256 colours; the caller
 * puts its own picture back */
void kfx_ui_ingame(const uint8_t *shot, int w, int h, const uint8_t (*rgb)[3]);
