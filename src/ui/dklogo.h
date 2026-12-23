/*
 * frank-dk1 — the logo: "Dungeon Keeper" in the antique letters of the game's
 * menus, cut in relief and burning; "Frank" the same in bronze
 * (tools/mklogo.py makes the pixels).
 *
 * Its colours are the palette's last LOGO_COLORS entries (theme.h's
 * LOGO_BASE): dklogo_palette() sets them in pal_master.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

typedef enum { LOGO_KEEPER_BIG, LOGO_FRANK_BIG, LOGO_KEEPER_SMALL, LOGO_FRANK_SMALL } dklogo_t;

void dklogo_palette(void);
int dklogo_width(dklogo_t which);
int dklogo_height(dklogo_t which);
/* with its top left at x, y, into the current target (gfx.h) */
void dklogo_draw(int x, int y, dklogo_t which);
