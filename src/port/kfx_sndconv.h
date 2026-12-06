/*
 * frank-dk1 — the sound banks converted for the board (tools/convert_sound.py,
 * kfx_sndconv.c): 4-bit IMA ADPCM at KFX_SND_RATE.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KFX_SND_RATE 11025u

extern int16_t kfx_adpcm_steps[89];
extern int8_t kfx_adpcm_index[16];

/* The converted bank (<bank>.fdk on the card, in the flash) of the bank at
 * path (a FatFs path, "./sound/sound.dat"); NULL if there is none. */
const uint8_t *kfx_sndconv_bank(const char *path, uint32_t *size);

#ifdef __cplusplus
}
#endif
