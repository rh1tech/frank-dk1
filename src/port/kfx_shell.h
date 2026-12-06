/*
 * frank-dk1 — the firmware's own screens: welcome (with the boot's log) and
 * errors, shown before the game's data is read (kfx_shell.c; frank-war2's
 * shell.h, in Dungeon Keeper's colours).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* the welcome screen up (again: its log cleared) */
void kfx_shell_welcome(void);
/* An error: TITLE in a red bar, HINT under it (wrapped). */
void kfx_shell_error(const char *title, const char *hint);
/* Lines into the log (and the console): plain, gold, red. */
void kfx_shell_printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void kfx_shell_highlight(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void kfx_shell_warn(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
/* The torches, the orb: palette steps; call as often as possible. */
void kfx_shell_tick(void);
/* a key pressed (or a mouse button) since the last call; ticks too */
bool kfx_shell_any_key(void);
/* milliseconds since the welcome screen came up */
uint32_t kfx_shell_shown_ms(void);
/* the game's picture from now on: the screen goes, its memory freed */
void kfx_shell_handover(void);

/* the engine's last "Error:" line (bflib_basics.c, marked frank-dk1) */
extern char kfx_last_error[160];

#ifdef __cplusplus
}
#endif
