/*
 * frank-dk1 — game files mirrored in the flash (kfx_flash.h).
 *
 * The region is KFX_FLASH_OFFSET..KFX_FLASH_END (the firmware ends below
 * it: CMakeLists.txt checks; frank-kickstart's sectors are above). Its first
 * sector is the directory, the files follow, each from a 4 KB boundary, in
 * the order they were first used. A file that no longer fits empties the
 * region (every mirror is copied again as it is used next), but only while
 * nothing has been mapped since boot: a mirror in use stays where it is,
 * and the file that does not fit is read from the card instead.
 *
 * Writing the flash: the flash and the PSRAM share the QSPI bus, so during
 * an erase or a program neither can be read. The operation runs from SRAM
 * with this core's interrupts off; core 1 goes on with the HDMI interrupt,
 * all in SRAM, the picture leaving the PSRAM meanwhile (kv_hold_psram). The
 * data goes through a 4 KB SRAM buffer, the XIP cache is cleaned first, and
 * the flash timing put back after (the ROM restores the boot one).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "kfx_flash.h"
#include "kfx_progress.h"

#include <stdio.h>
#include <string.h>

#include "ff.h"
#include "frank/input.h"
#include "frank/platform.h"
#include "hardware/flash.h"
#include "hardware/structs/qmi.h"
#include "hardware/sync.h"
#include "hardware/xip_cache.h"
#include "kfx_sound.h"
#include "kfx_video.h"
#include "pico/stdlib.h"

#ifndef KFX_FLASH_OFFSET
#define KFX_FLASH_OFFSET 0x400000u
#endif
#ifndef KFX_FLASH_END
#define KFX_FLASH_END 0xFBF000u /* frank-kickstart above */
#endif
#define SECTOR 4096u
#define MAGIC 0x324B4446u /* "FDK2" */
#define NAMELEN 48
#define MAX_FILES ((SECTOR - 16) / sizeof(entry_t))

_Static_assert(KFX_FLASH_OFFSET % SECTOR == 0 && KFX_FLASH_END % SECTOR == 0, "4 KB aligned");

typedef struct {
    char name[NAMELEN];  /* lower case; a converted file: "<source>:<kind>" */
    uint32_t size;       /* the bytes in flash */
    uint32_t stamp;      /* the source's FatFs date << 16 | time */
    uint32_t offset;     /* from KFX_FLASH_OFFSET */
    uint32_t complete;   /* 0: the copy was cut short */
    uint32_t srcsize;    /* the source file's size */
} entry_t;

typedef struct {
    uint32_t magic;
    uint32_t count;
    uint32_t next;       /* the first free offset */
    uint32_t reserved;
    entry_t e[];
} dir_t;

static uint8_t stage[SECTOR] __attribute__((aligned(4))); /* SRAM: the flash write source */
static bool mapped_since_boot; /* a pointer into the region is in use */

static const dir_t *flash_dir(void) { return (const dir_t *)(XIP_BASE + KFX_FLASH_OFFSET); }

static void __no_inline_not_in_flash_func(flash_op)(uint32_t offs, const uint8_t *data, uint32_t size)
{
    if (offs < KFX_FLASH_OFFSET || size > KFX_FLASH_END - offs) {
        printf("kfx_flash: refused %s at 0x%lx\n", data ? "write" : "erase", (unsigned long)offs);
        return;
    }
    uint32_t timing = qmi_hw->m[0].timing, rcmd = qmi_hw->m[0].rcmd, rfmt = qmi_hw->m[0].rfmt;
    uint32_t s = frank_input_flash_begin(); /* interrupts off (PIO-USB keeps its SOFs) */
    if (data)
        flash_range_program(offs, data, size);
    else
        flash_range_erase(offs, size);
    qmi_hw->m[0].timing = timing;
    qmi_hw->m[0].rcmd = rcmd;
    qmi_hw->m[0].rfmt = rfmt;
    __dsb();
    __isb();
    frank_input_flash_end(s);
}

/* one sector: erased, then programmed from stage */
static void write_sector(uint32_t offs)
{
    kfx_audio_hold(true);
    kv_hold_psram(true);
    xip_cache_clean_all();
    flash_op(offs, NULL, SECTOR);
    flash_op(offs, stage, SECTOR);
    kv_hold_psram(false);
    kfx_audio_hold(false);
    frank_watchdog_feed();
}

static void write_dir(const dir_t *d, uint32_t bytes)
{
    memset(stage, 0xFF, SECTOR);
    memcpy(stage, d, bytes);
    write_sector(KFX_FLASH_OFFSET);
}

/* the directory, or an empty one; in stage-sized SRAM */
static uint8_t dir_buf[SECTOR] __attribute__((aligned(4)));

static dir_t *load_dir(void)
{
    dir_t *d = (dir_t *)dir_buf;
    const dir_t *f = flash_dir();
    if (f->magic == MAGIC && f->count <= MAX_FILES && f->next >= SECTOR && f->next <= KFX_FLASH_END - KFX_FLASH_OFFSET) {
        memcpy(dir_buf, f, SECTOR);
    } else {
        memset(dir_buf, 0, SECTOR);
        d->magic = MAGIC;
        d->next = SECTOR;
    }
    return d;
}

static void lower(char *dst, const char *src, size_t n)
{
    size_t i = 0;
    for (; src[i] && i + 1 < n; i++)
        dst[i] = (char)((src[i] >= 'A' && src[i] <= 'Z') ? src[i] + 32 : src[i]);
    dst[i] = 0;
}

const uint8_t *kfx_flash_map(const char *path, uint32_t *size)
{
    char name[NAMELEN];
    lower(name, path, sizeof(name));
    if (strlen(path) >= NAMELEN)
        return NULL;
    FILINFO fi;
    if (f_stat(path, &fi) != FR_OK || (fi.fattrib & AM_DIR))
        return NULL;
    const uint32_t fsize = (uint32_t)fi.fsize;
    const uint32_t stamp = (uint32_t)fi.fdate << 16 | fi.ftime;
    const uint32_t region = KFX_FLASH_END - KFX_FLASH_OFFSET;

    dir_t *d = load_dir();
    for (uint32_t i = 0; i < d->count; i++) {
        entry_t *e = &d->e[i];
        if (strcmp(e->name, name) != 0)
            continue;
        if (e->complete && e->srcsize == fsize && e->stamp == stamp) {
            *size = fsize;
            mapped_since_boot = true;
            return (const uint8_t *)(XIP_BASE + KFX_FLASH_OFFSET + e->offset);
        }
        /* changed or cut short: forgotten (its room is not reused until a wipe) */
        d->e[i] = d->e[--d->count];
        break;
    }
    uint32_t need = (fsize + SECTOR - 1) & ~(SECTOR - 1);
    if (need > region - SECTOR)
        return NULL;
    if (d->next + need > region || d->count >= MAX_FILES) {
        if (mapped_since_boot) {
            printf("kfx_flash: no room for %s (%lu KB) until the next boot\n", path, (unsigned long)(fsize >> 10));
            return NULL;
        }
        printf("kfx_flash: full, starting over\n");
        memset(dir_buf, 0, SECTOR);
        d->magic = MAGIC;
        d->next = SECTOR;
    }

    FIL f;
    if (f_open(&f, path, FA_READ) != FR_OK)
        return NULL;
    entry_t *e = &d->e[d->count++];
    memset(e, 0, sizeof(*e));
    strcpy(e->name, name);
    e->size = fsize;
    e->srcsize = fsize;
    e->stamp = stamp;
    e->offset = d->next;
    d->next += need;
    /* the directory first, the entry marked incomplete: a cut copy is redone */
    write_dir(d, sizeof(dir_t) + d->count * sizeof(entry_t));

    printf("kfx_flash: copying %s (%lu KB) to the flash\n", path, (unsigned long)(fsize >> 10));
    char what[48];
    const char *base = strrchr(path, '/');
    snprintf(what, sizeof(what), "Copying %s to the flash", base ? base + 1 : path);
    kfx_progress_part_begin(what);
    uint32_t t0 = time_us_32();
    bool ok = true;
    for (uint32_t done = 0; done < fsize && ok; done += SECTOR) {
        UINT got = 0;
        memset(stage, 0xFF, SECTOR);
        ok = f_read(&f, stage, SECTOR, &got) == FR_OK && (got == SECTOR || done + got == fsize);
        if (ok)
            write_sector(KFX_FLASH_OFFSET + e->offset + done);
        kfx_progress_part(done + SECTOR, fsize);
    }
    f_close(&f);
    kfx_progress_part_end();
    if (!ok) {
        printf("kfx_flash: %s: read failed\n", path);
        return NULL;
    }
    d = load_dir(); /* the flash's, as written */
    d->e[d->count - 1].complete = 1;
    write_dir(d, sizeof(dir_t) + d->count * sizeof(entry_t));
    printf("kfx_flash: %s in %lu ms\n", path, (unsigned long)((time_us_32() - t0) / 1000));
    *size = fsize;
    mapped_since_boot = true;
    return (const uint8_t *)(XIP_BASE + KFX_FLASH_OFFSET + d->e[d->count - 1].offset);
}

/* ---- a file made on the board (a conversion), written as it is made ---- */
static struct {
    bool open;
    uint32_t base, cap, len, fill;
} wr;

const uint8_t *kfx_flash_find(const char *name, const char *source, uint32_t *size)
{
    char key[NAMELEN];
    lower(key, name, sizeof(key));
    FILINFO fi;
    if (f_stat(source, &fi) != FR_OK)
        return NULL;
    const uint32_t stamp = (uint32_t)fi.fdate << 16 | fi.ftime;
    const dir_t *d = flash_dir();
    if (d->magic != MAGIC)
        return NULL;
    for (uint32_t i = 0; i < d->count && i < MAX_FILES; i++) {
        const entry_t *e = &d->e[i];
        if (!strcmp(e->name, key) && e->complete && e->srcsize == (uint32_t)fi.fsize && e->stamp == stamp) {
            *size = e->size;
            mapped_since_boot = true;
            return (const uint8_t *)(XIP_BASE + KFX_FLASH_OFFSET + e->offset);
        }
    }
    return NULL;
}

bool kfx_flash_begin(const char *name, const char *source, uint32_t max_size)
{
    char key[NAMELEN];
    if (strlen(name) >= NAMELEN)
        return false;
    lower(key, name, sizeof(key));
    FILINFO fi;
    if (f_stat(source, &fi) != FR_OK)
        return false;
    const uint32_t region = KFX_FLASH_END - KFX_FLASH_OFFSET;
    uint32_t need = (max_size + SECTOR - 1) & ~(SECTOR - 1);
    dir_t *d = load_dir();
    for (uint32_t i = 0; i < d->count; i++)
        if (!strcmp(d->e[i].name, key)) {
            d->e[i] = d->e[--d->count];
            break;
        }
    if (d->next + need > region || d->count >= MAX_FILES) {
        if (mapped_since_boot || need > region - SECTOR)
            return false;
        memset(dir_buf, 0, SECTOR);
        d->magic = MAGIC;
        d->next = SECTOR;
    }
    entry_t *e = &d->e[d->count++];
    memset(e, 0, sizeof(*e));
    strcpy(e->name, key);
    e->stamp = (uint32_t)fi.fdate << 16 | fi.ftime;
    e->srcsize = (uint32_t)fi.fsize;
    e->offset = d->next;
    d->next += need;
    write_dir(d, sizeof(dir_t) + d->count * sizeof(entry_t));
    wr.open = true;
    wr.base = KFX_FLASH_OFFSET + e->offset;
    wr.cap = need;
    wr.len = 0;
    wr.fill = 0;
    return true;
}

bool kfx_flash_put(const void *data, uint32_t n)
{
    const uint8_t *p = data;
    if (!wr.open || wr.len + n > wr.cap)
        return false;
    while (n) {
        uint32_t k = SECTOR - wr.fill;
        if (k > n)
            k = n;
        if (wr.fill == 0)
            memset(stage, 0xFF, SECTOR);
        memcpy(stage + wr.fill, p, k);
        wr.fill += k;
        wr.len += k;
        p += k;
        n -= k;
        if (wr.fill == SECTOR) {
            write_sector(wr.base + wr.len - SECTOR);
            wr.fill = 0;
        }
    }
    return true;
}

/* the next offset the writer will put bytes at, from its start */
uint32_t kfx_flash_tell(void) { return wr.len; }

const uint8_t *kfx_flash_end(uint32_t *size)
{
    if (!wr.open)
        return NULL;
    if (wr.fill)
        write_sector(wr.base + wr.len - wr.fill);
    wr.open = false;
    dir_t *d = load_dir();
    entry_t *e = &d->e[d->count - 1];
    e->size = wr.len;
    e->complete = 1;
    write_dir(d, sizeof(dir_t) + d->count * sizeof(entry_t));
    mapped_since_boot = true;
    *size = wr.len;
    return (const uint8_t *)(XIP_BASE + wr.base);
}

void kfx_flash_wipe(void)
{
    memset(dir_buf, 0, SECTOR);
    write_dir((const dir_t *)dir_buf, 16);
}

/* each mirror against its file on the card, byte for byte */
void kfx_flash_verify(void)
{
    const dir_t *d = flash_dir();
    if (d->magic != MAGIC)
        return;
    for (uint32_t i = 0; i < d->count && i < MAX_FILES; i++) {
        const entry_t *e = &d->e[i];
        FIL f;
        if (f_open(&f, e->name, FA_READ) != FR_OK) {
            printf("  %s: not on the card\n", e->name);
            continue;
        }
        const uint8_t *m = (const uint8_t *)(XIP_BASE + KFX_FLASH_OFFSET + e->offset);
        uint32_t bad = 0, first_bad = 0xFFFFFFFFu;
        for (uint32_t done = 0; done < e->size; done += SECTOR) {
            UINT got = 0;
            if (f_read(&f, stage, SECTOR, &got) != FR_OK || !got)
                break;
            for (UINT k = 0; k < got; k++)
                if (stage[k] != m[done + k]) {
                    if (first_bad == 0xFFFFFFFFu)
                        first_bad = done + k;
                    bad++;
                }
            frank_watchdog_feed();
        }
        f_close(&f);
        printf("  %s: %lu bytes differ (first at %ld)\n", e->name, (unsigned long)bad,
               bad ? (long)first_bad : -1L);
    }
}

void kfx_flash_report(void)
{
    const dir_t *d = flash_dir();
    if (d->magic != MAGIC) {
        printf("kfx_flash: empty\n");
        return;
    }
    for (uint32_t i = 0; i < d->count && i < MAX_FILES; i++)
        printf("  %-40s %7lu KB at 0x%06lx%s\n", d->e[i].name, (unsigned long)(d->e[i].size >> 10),
               (unsigned long)(KFX_FLASH_OFFSET + d->e[i].offset), d->e[i].complete ? "" : " (incomplete)");
    printf("kfx_flash: %lu of %lu KB used\n", (unsigned long)(d->next >> 10),
           (unsigned long)((KFX_FLASH_END - KFX_FLASH_OFFSET) >> 10));
}
