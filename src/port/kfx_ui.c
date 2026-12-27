/*
 * frank-dk1 — the firmware's own screens in its flow (see kfx_ui.h), and the
 * settings they show.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "kfx_ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "frank/audio.h"
#include "frank/input.h"
#include "frank/platform.h"
#include "frank/video.h"
#include "hardware/clocks.h"
#include "hardware/structs/qmi.h"
#include "hardware/xip_cache.h"
#include "kfx_cfg.h"
#include "kfx_video.h"
#include "pico/stdlib.h"
#include "ui/ingame.h"
#include "ui/page.h"
#include "ui/settings_ui.h"
#include "ui/ui_core.h"
#include "ui/welcome.h"

#define BOARD DK_BOARD
#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

uint8_t *kfx_vbuf(void);          /* fsdl2.c */
int kfx_volume(int which, int v); /* kfx_game.c: the game's sliders */
static bool in_game;              /* the game's settings are loaded */

/* ---- the settings ---- */

#define APPLIED(name) \
    static int get_##name(void) { return kfx_cfg.name; } \
    static void set_##name(int v) { kfx_cfg.name = v; kfx_cfg_apply(); }
#if !KV_PIO /* (Z0: no scan lines) */
APPLIED(scanlines)
#endif
APPLIED(mouse)
APPLIED(mouse_invert)
static bool playing(void) { return in_game; }
static int get_music(void) { return kfx_volume(0, -1); }
static void set_music(int v) { kfx_volume(0, v); }
static int get_sfx(void) { return kfx_volume(1, -1); }
static void set_sfx(int v) { kfx_volume(1, v); }

static const int mem_mhz[] = {66, 84, 100, 126, 168};
static int index_of(const int *a, int n, int v) {
    for (int i = 0; i < n; i++)
        if (a[i] == v) return i;
    return n - 1;
}
static int get_cpu(void) { return kfx_cfg.cpu_mhz == CFG_CPU_MHZ; }
static void set_cpu(int v) { kfx_cfg.cpu_mhz = v ? CFG_CPU_MHZ : CFG_CPU_SAFE; }
static int get_psram(void) { return index_of(mem_mhz, 5, kfx_cfg.psram_mhz); }
static void set_psram(int v) { kfx_cfg.psram_mhz = mem_mhz[v]; }
static bool psram_ok(int v) { return mem_mhz[v] <= kfx_cfg_psram_top(); }
static int get_flash(void) { return index_of(mem_mhz, 5, kfx_cfg.flash_mhz); }
static void set_flash(int v) { kfx_cfg.flash_mhz = mem_mhz[v]; }
static bool flash_ok(int v) { return mem_mhz[v] <= kfx_cfg_flash_top(); }
static void reset_clocks(void) { kfx_cfg_default_clocks(); }
static void set_audio(int v) { kfx_cfg.audio = v; }
/* the outputs this board has. The HAT by its board file, not by asking the
 * bus: its I2C pins may be the PS/2 port (Z0), probed while it runs. */
static bool audio_ok(int v) {
    switch (v) {
    case CFG_AUDIO_AUTO: return true;
    case CFG_AUDIO_HDMI: return frank_audio_available(FRANK_AUDIO_HDMI);
    case CFG_AUDIO_SPEAKER: return frank_audio_available(FRANK_AUDIO_SPEAKER);
    case CFG_AUDIO_HEADPHONES: return frank_audio_available(FRANK_AUDIO_HEADPHONES);
#ifdef FRANK_HAS_AUDIO_HAT
    case CFG_AUDIO_HAT: return true;
#endif
    default: return false;
    }
}
/* an output this board has not (the card's ini written by another) shows as AUTO, which is what plays; the ini
 * keeps it until another is chosen */
static int get_audio(void) { return audio_ok(kfx_cfg.audio) ? kfx_cfg.audio : CFG_AUDIO_AUTO; }
static const char *version_text(void) {
    static char buf[48];
    snprintf(buf, sizeof buf, "v%s  \xC2\xB7  %s", FW_VERSION, BOARD);
    return buf;
}
static const char *clocks_text(void) {
    static char buf[48];
    const unsigned sys = (unsigned)(clock_get_hz(clk_sys) / 1000000);
    const unsigned m1 = (qmi_hw->m[1].timing & QMI_M1_TIMING_CLKDIV_BITS) >> QMI_M1_TIMING_CLKDIV_LSB;
    const unsigned m0 = (qmi_hw->m[0].timing & QMI_M0_TIMING_CLKDIV_BITS) >> QMI_M0_TIMING_CLKDIV_LSB;
    snprintf(buf, sizeof buf, "%u / %u / %u MHz", sys, m1 ? sys / m1 : 0, m0 ? sys / m0 : 0);
    return buf;
}

/* ---- the items ---- */

static const char *const audio_opts[] = {"Board", "HDMI", "Speaker", "Headphones", "HAT"};
static const char *const mem_opts[] = {"66 MHz", "84 MHz", "100 MHz", "126 MHz", "168 MHz"};
static const char *const cpu_opts[] = {"378 MHz", "504 MHz"};
static const char *const mouse_opts[] = {"Normal", "Inverted"};

#define CLOCK_HELP " From the next start; one that hangs comes back at the safe clocks."

static const si_item_t picture[] = {
#if !KV_PIO
    {"Scan lines", SI_INT, 0, 10, .get = get_scanlines, .set = set_scanlines,
     .help = "An old monitor's look in the dungeon: how dark each second line of the picture is. 0: none."},
#endif
    {"FPS counter", SI_BOOL, .var = &kfx_cfg.show_fps, .help = "Pictures a second, top right, in the dungeon."},
};

static const si_item_t sound[] = {
    {"Output", SI_RADIO, 0, 4, audio_opts, NULL, audio_ok, .get = get_audio, .set = set_audio,
     .help = "Board: its DAC, a HAT or PWM, the picture plain DVI (also DEL held at power-on). HDMI: in the cable."},
    {"Music", SI_INT, 0, 10, .visible = playing, .get = get_music, .set = set_music, .help = "The CD's music; the game's own Options have it too."},
    {"Sounds", SI_INT, 0, 10, .visible = playing, .get = get_sfx, .set = set_sfx, .help = "The dungeon's sounds and the voices."},
};

static const si_item_t mouse[] = {
    {"Speed", SI_INT, 1, 20, .get = get_mouse, .set = set_mouse, .help = "How far the hand goes for the pointer's way across the screen."},
    {"Up and down", SI_RADIO, 0, 1, mouse_opts, .get = get_mouse_invert, .set = set_mouse_invert,
     .help = "Inverted: for a mouse that goes the wrong way."},
};

static const si_item_t system_items[] = {
    {"CPU clock", SI_RADIO, 0, 1, cpu_opts, .get = get_cpu, .set = set_cpu, .help = "504 MHz: 60 pictures a second. 378 MHz: cooler, slower." CLOCK_HELP},
    {"PSRAM clock", SI_RADIO, 0, 4, mem_opts, NULL, psram_ok, .get = get_psram, .set = set_psram,
     .help = "At most: the game's memory (the board's top by default)." CLOCK_HELP},
    {"Flash clock", SI_RADIO, 0, 4, mem_opts, NULL, flash_ok, .get = get_flash, .set = set_flash,
     .help = "At most: the firmware's memory (the board's top by default)." CLOCK_HELP},
    {"Default clocks", SI_ACTION, .run = reset_clocks, .help = "504 MHz and the board's own memory speeds, from the next start."},
    {"Welcome screen", SI_BOOL, .var = &kfx_cfg.welcome, .help = "The dungeon's heart when the board starts."},
    {"Clocks now", SI_INFO, .text = clocks_text, .help = "CPU, PSRAM and flash, as they run."},
    {"Version", SI_INFO, .text = version_text, .help = "FRANK Dungeon Keeper: KeeperFX 1.4.0 (GPL-2.0, github.com/dkfans/keeperfx) on the RP2350. rh1.tech"},
};

static const si_cat_t cats[] = {
    {"Picture", picture, COUNT(picture), NULL},
    {"Sound", sound, COUNT(sound), NULL},
    {"Mouse", mouse, COUNT(mouse), NULL},
    {"System", system_items, COUNT(system_items), NULL},
};

static void restart(void) { frank_reboot(false); }

static void run_settings(void) {
    const kfx_cfg_t was = kfx_cfg;
    static const settings_ui_ctx_t ctx = {.board = BOARD, .version = FW_VERSION, .cats = cats, .ncats = COUNT(cats)};
    settings_ui_run(&ctx, 0);
    printf("settings: %s\n", kfx_cfg_save() ? "saved" : "NOT saved");
    if (in_game) kfx_volume(2, 0);   /* the game's own file */
    kfx_cfg_apply();
    if (kfx_cfg.cpu_mhz != was.cpu_mhz || kfx_cfg.psram_mhz != was.psram_mhz || kfx_cfg.flash_mhz != was.flash_mhz) {
        printf("settings: new clocks, restarting\n");
        restart();
    }
    if (kfx_cfg.audio != was.audio) kfx_cfg_open_audio();
}

/* ---- the screen ---- */

/* the odd rows' half goes past the XIP cache from here (kfx_video.h) */
static void screen_on(void) {
    static const uint32_t black[256];
    uint8_t *odd = kfx_pool + KFX_UI_ODD;
    ui_hal_palette(black);
    kv_wait_vsync();
    xip_cache_clean_range((uintptr_t)odd - XIP_BASE, 640 * 240);
    xip_cache_invalidate_range((uintptr_t)odd - XIP_BASE, 640 * 240);
    ui_init();
    kv_set_source_split(kfx_vbuf(), odd, 480);
}

void kfx_ui_init(void) { kfx_ui_inject_init(); }

/* ---- before the game ---- */

static uint8_t *loading_odd;   /* the loading page's odd rows, once kfx_pool is the engine's */

static void loading_page(void) {
    theme_load_palette();
    page_draw(BOARD, FW_VERSION);
    text_draw_center(&font_title, GFX_W / 2, 240, "Loading", RAMP_ACCENT);
    text_level_max(9);
    text_draw_center(&font_small, GFX_W / 2, UI_FOOTER_Y + 30, "F12 in the game: menu and settings", RAMP_CHROME);
    text_level_max(15);
    ui_mouse_show(false);
    ui_show(0);
    ui_present();
    ui_fade_in(8);
    uint8_t *odd = loading_odd = frank_psram_malloc(640 * 240);
    if (odd) {
        xip_cache_clean_range((uintptr_t)odd - XIP_BASE, 640 * 240);
        xip_cache_invalidate_range((uintptr_t)odd - XIP_BASE, 640 * 240);
        for (int y = 0; y < 240; y++) memcpy(kv_uncached(odd) + y * 640, ui_back + (2 * y + 1) * 640, 640);
    }
    kv_set_source_split(kfx_vbuf(), odd, 480);
    kv_wait_vsync();
    kv_wait_vsync();
}

void kfx_ui_handover(void) {
    in_game = true;
    if (!loading_odd) return;
    kv_set_source(NULL, 0, 0);
    kv_wait_vsync();
    kv_wait_vsync();   /* core 1 off the odd half */
    free(loading_odd);
    loading_odd = NULL;
}

void kfx_ui_start(const char *notice) {
    screen_on();
    kfx_cfg_boot_ok();   /* the menus are up: the clocks work */
    if ((kfx_cfg.welcome || notice) && welcome_run(BOARD, FW_VERSION, clocks_text(), notice)) run_settings();
    loading_page();
}

void kfx_ui_error(const char *title, const char *line1, const char *line2, const char *hint, bool (*ready)(void)) {
    printf("ERROR: %s: %s %s\n", title, line1, line2 ? line2 : "");
    screen_on();
    kfx_cfg_boot_ok();
    theme_load_palette();
    page_draw(BOARD, FW_VERSION);
    text_draw_center(&font_title, GFX_W / 2, 170, title, RAMP_ACCENT);
    int y = 220;
    y += 24 * text_draw_wrap(&font_body, 60, y, GFX_W - 120, 24, 4, line1, RAMP_TEXT, true) + 8;
    if (line2) text_draw_wrap(&font_body, 60, y, GFX_W - 120, 24, 4, line2, RAMP_MUTED, true);
    if (hint) text_draw_center(&font_small, GFX_W / 2, UI_FOOTER_Y + 30, hint, RAMP_CHROME);
    ui_mouse_show(false);
    ui_show(0);
    ui_present();
    ui_fade_in(12);
    ui_input_flush();
    for (uint32_t n = 1;; n++) {
        ui_hal_wait_vblank();
        const uint32_t in = ui_input(NULL);
        if (in & ~UI_BTN_MOUSE || ui_clicked) restart();
        if (ready && n % 60 == 0 && ready()) restart();
    }
}

/* ---- over the game ---- */

void kfx_ui_ingame(const uint8_t *shot, int w, int h, const uint8_t (*rgb)[3]) {
    screen_on();
    const ingame_ctx_t ic = {.shot = shot, .w = w, .h = h, .rgb = rgb};
    for (;;) {
        const ig_result_t r = ingame_menu(&ic);
        if (r == IG_QUIT) restart();
        if (r == IG_RESUME) break;
        run_settings();
    }
}
