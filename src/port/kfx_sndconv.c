/*
 * frank-dk1 — the sound banks as the board plays them: converted on a
 * computer by tools/convert_sound.py (sound.dat -> sound.fdk, the speech
 * bank likewise), copied once into the flash mirror (kfx_flash.c) and
 * played from there in place (kfx_sound.c). Converting on the board took
 * minutes of flash writes with the USB stalled; a computer does it in
 * seconds.
 *
 * The .fdk file: "FDKS", the number of samples (16 bits), two zero bytes,
 * then for each sample offset (from the file's start), frames, sfx id, a
 * valid flag and the rate (12 bytes), then the samples: 4-bit IMA ADPCM, two
 * frames to a byte, low nibble first, each from a fresh state (predictor 0,
 * step index 0).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "kfx_sndconv.h"

#include <string.h>

#include "kfx_flash.h"

/* IMA ADPCM; in SRAM: core 1 decodes with them */
int16_t kfx_adpcm_steps[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
    107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
    876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871,
    5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385,
    24623, 27086, 29794, 32767,
};
int8_t kfx_adpcm_index[16] = {-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8};

const uint8_t *kfx_sndconv_bank(const char *path, uint32_t *size)
{
    /* path is the original bank ("./sound/sound.dat"): its .fdk beside it */
    char fdk[96];
    size_t n = strlen(path);
    if (n < 4 || n + 1 > sizeof(fdk))
        return NULL;
    memcpy(fdk, path, n - 4);
    strcpy(fdk + n - 4, ".fdk");
    const uint8_t *b = kfx_flash_map(fdk, size);
    if (b && (*size < 8 || memcmp(b, "FDKS", 4) != 0))
        return NULL;
    return b;
}
