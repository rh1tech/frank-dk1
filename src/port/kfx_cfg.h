/*
 * frank-dk1 — the firmware's settings (F12): key=value lines in frank-dk1.ini
 * at the root of the SD card, and the clocks among them. The volumes are the
 * game's own (settings.dat).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    int cpu_mhz;            /* 504, or 378 */
    int psram_mhz;          /* the PSRAM's top speed: 66 (safe) .. the board's */
    int flash_mhz;          /* the flash's, the same */
    int show_fps;
    int scanlines;          /* 0 none .. 10 */
    int audio;              /* the sound output, CFG_AUDIO_* */
    int welcome;            /* the welcome screen at boot */
    int mouse;              /* the mouse's speed, in tenths of its counts: 1..20 */
    int mouse_invert;       /* its up and down as frank-sdk gives them */
} kfx_cfg_t;

/* the sound output (frank-sdk): auto (a HAT, the DAC or PWM, as it finds
 * them; plain DVI in the HDMI cable), HDMI, or a codec's */
enum { CFG_AUDIO_AUTO, CFG_AUDIO_HDMI, CFG_AUDIO_SPEAKER, CFG_AUDIO_HEADPHONES, CFG_AUDIO_HAT, CFG_AUDIO_COUNT };

extern kfx_cfg_t kfx_cfg;
extern bool kfx_clocks_reverted;      /* the last start with the chosen clocks failed */

#define CFG_CPU_MHZ 504
#define CFG_CPU_SAFE 378   /* the slower one offered; the safe start is 504 (many TVs take no HDMI from 378) */
#define CFG_MEM_SAFE 66

/* read, or the defaults without a card */
void kfx_cfg_load(bool card);
/* the clocks put to work (the SD card is to be mounted again) */
void kfx_cfg_clocks(void);
void kfx_cfg_default_clocks(void);
int kfx_cfg_psram_top(void), kfx_cfg_flash_top(void);
void kfx_cfg_dvi_check(void);         /* DEL at power-on: the defaults back, saved */
void kfx_cfg_boot_ok(void);           /* the menus are up: the clocks are proven */
bool kfx_cfg_save(void);
void kfx_cfg_apply(void);             /* the picture and the mouse, at once */
void kfx_cfg_open_audio(void);        /* the sound output chosen */
