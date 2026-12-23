/*
 * frank-dk1 — the card's directories and FAT kept in the PSRAM (link:
 * --wrap=disk_read, disk_write, disk_initialize): FatFs reads a directory from its start for
 * each file it opens, one sector at a time, and the levels' ones have hundreds
 * of files (the list of map packs took 10 s). Single sectors only: a file's
 * long reads go straight to the card.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <string.h>

#include "ff.h"
#include "diskio.h"

#define LINES 160 /* 80 KB */

DRESULT __real_disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count);
DSTATUS __real_disk_initialize(BYTE pdrv);
DRESULT __real_disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count);

static uint8_t data[LINES][512] __attribute__((section(".psram_bss"), aligned(8)));
static uint32_t tag[LINES] __attribute__((section(".psram_bss"))); /* sector + 1 */
static uint8_t index_of[256] __attribute__((section(".psram_bss"))); /* line + 1, by the sector's low bits: a hint */
static uint32_t seed = 1;

static int find(uint32_t t)
{
    int h = index_of[t & 255];
    if (h && tag[h - 1] == t)
        return h - 1;
    for (int i = 0; i < LINES; i++)
        if (tag[i] == t)
            return i;
    return -1;
}

DRESULT __wrap_disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count)
{
    if (pdrv || count != 1)
        return __real_disk_read(pdrv, buff, sector, count);
    const uint32_t t = (uint32_t)sector + 1;
    int i = find(t);
    if (i < 0) {
        DRESULT r = __real_disk_read(pdrv, buff, sector, 1);
        if (r != RES_OK)
            return r;
        /* any line: the oldest would be the next one wanted, when a
         * directory longer than this is read again and again */
        seed = seed * 1664525u + 1013904223u;
        i = (int)((seed >> 16) % LINES);
        memcpy(data[i], buff, 512);
        tag[i] = t;
    } else {
        memcpy(buff, data[i], 512);
    }
    index_of[t & 255] = (uint8_t)(i + 1);
    return RES_OK;
}

DRESULT __wrap_disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count)
{
    if (!pdrv)
        for (int i = 0; i < LINES; i++)
            if (tag[i] > (uint32_t)sector && tag[i] <= (uint32_t)sector + count)
                tag[i] = 0;
    return __real_disk_write(pdrv, buff, sector, count);
}

DSTATUS __wrap_disk_initialize(BYTE pdrv)
{
    memset(tag, 0, sizeof(tag)); /* another card, maybe */
    return __real_disk_initialize(pdrv);
}
