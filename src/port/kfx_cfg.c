/*
 * frank-dk1 — the firmware's own settings (see kfx_cfg.h): plain key=value
 * lines in frank-dk1.ini at the root of the SD card. Without one, 1.03's
 * /keeper/frank.cfg is read.
 *
 * The clocks: the image starts at the safe ones, 504 / 66 / 66 MHz (CPU,
 * PSRAM, flash). The settings' ones (504 MHz and the board's own top memory
 * speeds by default) are put to work here, before the picture and the sound
 * start, and the PSRAM is tested at them. A clock that does not work must not
 * lock the board out: while a start with them is on trial, watchdog scratch 3
 * says so and the watchdog is short; the menus coming up end the trial. A
 * start that hangs or crashes before then comes back with the mark set, and
 * the clocks go to the safe ones, as after a failed PSRAM test. DEL held at
 * power-on (frank-sdk: DVI) puts the sound back on the board's output and the
 * clocks back to their defaults.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "kfx_cfg.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ff.h"
#include "frank/audio.h"
#include "frank/input.h"
#include "frank/platform.h"
#include "frank/psram.h"
#include "frank/video.h"
#include "hardware/clocks.h"
#include "hardware/vreg.h"
#include "hardware/watchdog.h"
#include "hardware/xip_cache.h"
#include "kfx_sound.h"
#include "kfx_video.h"
#include "pico/stdlib.h"

#define INI_PATH "/frank-dk1.ini"
#define OLD_PATH "/keeper/frank.cfg"

extern int kfx_mouse_speed, kfx_mouse_invert; /* fsdl2.c */

kfx_cfg_t kfx_cfg;
bool kfx_clocks_reverted;

static bool guard_armed;

static const char *const audio_names[CFG_AUDIO_COUNT] = {"auto", "hdmi", "speaker", "headphones", "hat"};

/* the settings: their names in the ini, their limits, their defaults; those
 * with names for their values */
static const struct { const char *name; int *var; int lo, hi, def; const char *const *names; } items[] = {
    {"cpu_mhz", &kfx_cfg.cpu_mhz, CFG_CPU_SAFE, CFG_CPU_MHZ, CFG_CPU_MHZ},
    {"psram_mhz", &kfx_cfg.psram_mhz, 0, 200, 0},
    {"flash_mhz", &kfx_cfg.flash_mhz, 0, 200, 0},
    {"show_fps", &kfx_cfg.show_fps, 0, 1, 0},
    {"scanlines", &kfx_cfg.scanlines, 0, 10, 0},
    {"audio", &kfx_cfg.audio, 0, CFG_AUDIO_COUNT - 1, 0, audio_names},
    {"welcome", &kfx_cfg.welcome, 0, 1, 1},
    {"mouse_speed", &kfx_cfg.mouse, 1, 20, 5},
    {"mouse_invert", &kfx_cfg.mouse_invert, 0, 1, 0},
};
#define ITEMS (sizeof items / sizeof items[0])

static void set_item(const char *name, const char *v) {
    for (unsigned k = 0; k < ITEMS; k++) {
        if (strcmp(name, items[k].name)) continue;
        int n = atoi(v);
        if (items[k].names) {
            n = items[k].def;
            for (int i = items[k].lo; i <= items[k].hi; i++)
                if (!strcmp(v, items[k].names[i])) n = i;
        }
        *items[k].var = n < items[k].lo ? items[k].lo : n > items[k].hi ? items[k].hi : n;
    }
}

static void load(bool card) {
    for (unsigned k = 0; k < ITEMS; k++) *items[k].var = items[k].def;
    kfx_cfg_default_clocks();
    if (!card) return;
    FIL f;
    bool old = false;
    if (f_open(&f, INI_PATH, FA_READ) != FR_OK) {
        if (f_open(&f, OLD_PATH, FA_READ) != FR_OK) return;
        old = true;
    }
    char line[96];
    while (f_gets(line, sizeof line, &f)) {
        char *v = strchr(line, '=');
        if (!v) continue;
        *v++ = 0;
        v[strcspn(v, "\r\n")] = 0;
        if (!old) set_item(line, v);
        else if (!strcmp(line, "mouse")) kfx_cfg.mouse = atoi(v) < 10 ? 1 : atoi(v) > 200 ? 20 : atoi(v) / 10;
        else if (!strcmp(line, "mouseinvert")) kfx_cfg.mouse_invert = atoi(v) != 0;
        else if (!strcmp(line, "output")) kfx_cfg.audio = strcmp(v, "hdmi") ? CFG_AUDIO_AUTO : CFG_AUDIO_HDMI;
    }
    f_close(&f);
    if (kfx_cfg.cpu_mhz != CFG_CPU_SAFE) kfx_cfg.cpu_mhz = CFG_CPU_MHZ;
}

static bool write(void) {
    FIL f;
    if (f_open(&f, INI_PATH, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return false;
    for (unsigned k = 0; k < ITEMS; k++) {
        const int v = *items[k].var;
        if (items[k].names) f_printf(&f, "%s=%s\n", items[k].name, items[k].names[v]);
        else f_printf(&f, "%s=%d\n", items[k].name, v);
    }
    return f_close(&f) == FR_OK;
}

bool kfx_cfg_save(void) { return write(); }

// the memories' tops: the board file's (its tuned speeds), 133 / 66 without
int kfx_cfg_psram_top(void) {
#ifdef FRANK_BOARD_PSRAM_MHZ
    return FRANK_BOARD_PSRAM_MHZ;
#else
    return 133;
#endif
}
int kfx_cfg_flash_top(void) {
#ifdef FRANK_BOARD_FLASH_MHZ
    return FRANK_BOARD_FLASH_MHZ;
#else
    return 66;
#endif
}

void kfx_cfg_default_clocks(void) {
    kfx_cfg.cpu_mhz = CFG_CPU_MHZ;
    kfx_cfg.psram_mhz = kfx_cfg_psram_top();   // the game lives there: every MHz counts
    kfx_cfg.flash_mhz = kfx_cfg_flash_top();
}

static void safe_clocks(void) {
    kfx_cfg.cpu_mhz = CFG_CPU_MHZ;   // not 378: many TVs take no HDMI from it
    kfx_cfg.psram_mhz = kfx_cfg.flash_mhz = CFG_MEM_SAFE;
}

// frank-sdk sets voltage, flash timing and the clock in a safe order; the
// board file's flash read delay at its own clock and flash speed, the rule's
// at any other
static void set_clocks(int cpu, int psram, int flash) {
    const unsigned v = cpu >= 444 ? VREG_VOLTAGE_1_65 : VREG_VOLTAGE_1_50;
    int rx = -1;
#if defined(FRANK_BOARD_FLASH_RXDELAY) && defined(FRANK_BOARD_FLASH_MHZ)
    if (cpu == FRANK_BOARD_CPU_MHZ && flash >= FRANK_BOARD_FLASH_MHZ) rx = FRANK_BOARD_FLASH_RXDELAY;
#endif
    xip_cache_clean_all();   // nothing written back to the PSRAM at the new timing but new data
    if (!frank_clocks_apply((unsigned)cpu, v, (unsigned)flash, rx)) printf("clocks: %d MHz cannot be made\n", cpu);
    frank_psram_retime((unsigned)psram);
    frank_console_reclock();
}

// a pattern and its inverse over a block of the PSRAM, past the cache
#define TEST_BYTES (256u * 1024u)
static bool psram_test(void) {
    uint32_t *buf = frank_psram_malloc(TEST_BYTES);
    if (!buf) return true;   // nothing to test with
    volatile uint32_t *u = (volatile uint32_t *)((uintptr_t)buf - FRANK_PSRAM_BASE + FRANK_PSRAM_NOCACHE);
    bool ok = true;
    for (uint32_t inv = 0; inv < 2 && ok; inv++) {
        for (unsigned i = 0; i < TEST_BYTES / 4; i++) u[i] = (i * 0x9E3779B9u + 0x5A5A0F0Fu) ^ -inv;
        for (unsigned i = 0; i < TEST_BYTES / 4 && ok; i++) ok = u[i] == ((i * 0x9E3779B9u + 0x5A5A0F0Fu) ^ -inv);
    }
    xip_cache_invalidate_range((uintptr_t)buf - XIP_BASE, TEST_BYTES);
    free(buf);
    return ok;
}

// watchdog scratch 3 (frank-sdk keeps 0, 5 and 6): a start on trial
#define SCRATCH 3
#define TRYING 0x444B0001u   // "DK"


// a restart that was asked for (the console's, picotool's by it) is no hang,
// whenever it comes (linked with --wrap)
void __real_frank_reboot_clean(bool bootsel);
void __wrap_frank_reboot_clean(bool bootsel) {
    watchdog_hw->scratch[SCRATCH] = 0;
    __real_frank_reboot_clean(bootsel);
}

// "~C audio auto|hdmi|speaker|headphones|hat~": the sound output from the
// next start, saved (the bench)
static void cmd_audio(const char *args) {
    int k = 0;
    while (k < CFG_AUDIO_COUNT && strcmp(args, audio_names[k])) k++;
    if (!strcmp(args, "analog")) k = CFG_AUDIO_AUTO;
    if (k == CFG_AUDIO_COUNT) {
        printf("audio: %s (audio auto|hdmi|speaker|headphones|hat)\n", audio_names[kfx_cfg.audio]);
        return;
    }
    kfx_cfg.audio = k;
    printf("audio: %s from the next start, %s\n", audio_names[k], write() ? "saved" : "NOT saved");
}

// the bench, without a keyboard or a board that hangs: "~C dvi~" is DEL at
// power-on (frank-sdk's forced DVI); "~C hang~" restarts as a start that
// hung at the chosen clocks would
static void cmd_dvi(const char *a) {
    (void)a;
    frank_video_force_dvi();
}
static void cmd_hang(const char *a) {
    (void)a;
    printf("hang: restarting with the trial mark set\n");
    watchdog_hw->scratch[SCRATCH] = TRYING;
    __real_frank_reboot_clean(false);
}

/* "cfg NAME VALUE [save]": a setting as in the ini, now; saved with a restart */
static void cmd_cfg(const char *a) {
    char name[20], what[8] = "";
    int v;
    if (sscanf(a, "%19s %d %7s", name, &v, what) < 2) return;
    for (unsigned k = 0; k < ITEMS; k++)
        if (!strcmp(name, items[k].name)) *items[k].var = v < items[k].lo ? items[k].lo : v > items[k].hi ? items[k].hi : v;
    if (!strcmp(what, "save")) {
        write();
        frank_reboot_clean(false);
    }
    kfx_cfg_apply();
}

void kfx_cfg_load(bool card) {
    const uint32_t mark = watchdog_hw->scratch[SCRATCH];
    watchdog_hw->scratch[SCRATCH] = 0;
    load(card);
    frank_console_add("cfg", cmd_cfg, "NAME VALUE [save]: a setting of frank-dk1.ini, now; saved, with a restart");
    frank_console_add("audio", cmd_audio, "auto|hdmi|speaker|headphones|hat: the sound output from the next start (saved)");
    frank_console_add("dvi", cmd_dvi, "as DEL held at power-on: DVI, the sound and clocks to their defaults (saved)");
    frank_console_add("hang", cmd_hang, "restart as a start that hung at the chosen clocks (the bench)");
    if (kfx_cfg.psram_mhz > kfx_cfg_psram_top()) kfx_cfg.psram_mhz = kfx_cfg_psram_top();
    if (kfx_cfg.flash_mhz > kfx_cfg_flash_top()) kfx_cfg.flash_mhz = kfx_cfg_flash_top();
    if (mark == TRYING && card) {
        printf("clocks: the last start at %d / %d / %d MHz did not finish: back to the safe ones\n", kfx_cfg.cpu_mhz,
               kfx_cfg.psram_mhz, kfx_cfg.flash_mhz);
        safe_clocks();
        kfx_clocks_reverted = true;
        write();
    }
    kfx_cfg_apply();
}

void kfx_cfg_clocks(void) {
    watchdog_hw->scratch[SCRATCH] = TRYING;   // a hang from here: the safe clocks next time
    frank_watchdog_start(8000);
    guard_armed = true;
    set_clocks(kfx_cfg.cpu_mhz, kfx_cfg.psram_mhz, kfx_cfg.flash_mhz);
    if (!psram_test()) {
        printf("clocks: the PSRAM failed its test at %d MHz: back to the safe clocks\n", kfx_cfg.psram_mhz);
        safe_clocks();
        set_clocks(kfx_cfg.cpu_mhz, kfx_cfg.psram_mhz, kfx_cfg.flash_mhz);
        kfx_clocks_reverted = true;
        write();
    }
    printf("clocks: %lu / %d / %d MHz (CPU / PSRAM / flash at most)\n", (unsigned long)(clock_get_hz(clk_sys) / 1000000),
           kfx_cfg.psram_mhz, kfx_cfg.flash_mhz);
}

// DEL held at power-on (frank-sdk forced DVI): the sound on the board's
// output and the clocks at their defaults from the next start, saved, so the
// next boots start in DVI too
void kfx_cfg_dvi_check(void) {
    static bool done;
    if (done || !frank_video_dvi_forced()) return;
    done = true;
    kfx_cfg.audio = CFG_AUDIO_AUTO;
    kfx_cfg_default_clocks();
    printf("DEL at power-on: DVI, the sound on the board's output, the clocks %d / %d / %d MHz: %s\n", kfx_cfg.cpu_mhz,
           kfx_cfg.psram_mhz, kfx_cfg.flash_mhz, write() ? "saved" : "NOT saved");
}

void kfx_cfg_boot_ok(void) {
    frank_boot_ok();  // frank-sdk's boot guard: this boot counts as good
    if (!guard_armed) return;
    guard_armed = false;
    watchdog_hw->scratch[SCRATCH] = 0;   // the clocks work
    frank_watchdog_start(16000);  // the platform's period again
}

void kfx_cfg_apply(void) {
    kv_set_scanlines(kfx_cfg.scanlines);
    kfx_mouse_speed = kfx_cfg.mouse * 10;
    kfx_mouse_invert = kfx_cfg.mouse_invert;
}

void kfx_cfg_open_audio(void) {
    static const uint8_t out[CFG_AUDIO_COUNT] = {FRANK_AUDIO_AUTO, FRANK_AUDIO_HDMI, FRANK_AUDIO_SPEAKER,
                                                 FRANK_AUDIO_HEADPHONES, FRANK_AUDIO_HAT};
    kfx_audio_set_output(out[kfx_cfg.audio]);
}
