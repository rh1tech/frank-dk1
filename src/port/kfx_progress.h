/*
 * frank-dk1 — the progress screen: a title, a bar and a line under it,
 * shown while the game loads a level and while files are copied into the
 * flash (kfx_progress.c).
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

/* the screen up, the bar empty, TITLE above it */
void kfx_progress_begin(const char *title);

/* A bar along the bottom of the game's own loading screen (the menus' mode,
 * its own picture kept): STEPS steps (kfx_progress_step) take it to
 * STEPS_PERMILLE, and the clock against EXPECT_MS (the load as measured)
 * moves it on as well, whichever is further; it goes when the game shows its
 * next frame. */
void kfx_progress_begin_onscreen(int steps, int steps_permille, uint32_t expect_ms);

/* the file reads (kfx_fs.c): the clock's part of the loading screen's bar */
void kfx_progress_tick(void);

/* the bar at PERMILLE (0..1000), DETAIL under it (NULL: as it was) */
void kfx_progress_set(int permille, const char *detail);

/* Steps of a long part (each config file the engine loads, config.c):
 * the bar from where it is to TO_PERMILLE in STEPS equal steps; a step
 * past them leaves it there. NAME (the file) is on the console with the
 * step's time. */
void kfx_progress_range(int to_permille, int steps);
void kfx_progress_step(const char *name);

/* the bar full; the screen goes at the game's next frame (kfx_progress_flip) */
void kfx_progress_end(void);

/* A part within whatever is shown (a file copied into the flash): the bar
 * shows the part's DONE of TOTAL meanwhile, DETAIL under it; with nothing
 * shown, the part has a screen of its own. */
void kfx_progress_part_begin(const char *detail);
void kfx_progress_part(uint32_t done, uint32_t total);
void kfx_progress_part_end(void);

/* fsdl2.c, at a frame shown: true if the screen is to go now (once) */
bool kfx_progress_flip(void);

#ifdef __cplusplus
}
#endif
