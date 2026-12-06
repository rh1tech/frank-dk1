/*
 * frank-dk1 — the board's main(): frank-sdk up, the picture on core 1, the
 * microSD mounted and the game's directory made the current one, then
 * KeeperFX's own main (kfxmain).
 *
 * The game's files are in /keeper on the card: the original game's DATA,
 * LDATA, LEVELS, SOUND and the rest, with KeeperFX's own files beside them
 * (keeperfx.cfg, fxdata/, campgns/, ...), as a KeeperFX install has them.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "frank/input.h"
#include "frank/platform.h"
#include "frank/storage.h"
#include "kfx_flash.h"
#include "kfx_sound.h"
#include "kfx_sprcache.h"
#include "kfx_video.h"
#include "kfx_shell.h"
#include "diskio.h"
#include "hardware/clocks.h"
#include "hardware/sync.h"
#include "hardware/xip_cache.h"
#include "pico/stdlib.h"

#define DK_DIR "/keeper"

int kfxmain(int argc, char *argv[]);
void kfx_unaligned_init(void);
void kfx_unaligned_report(void);
void kfx_heapwatch_report(void);
void kfx_game_report(void);
void kfx_sound_report(void);
void kfx_sound_test(int n);
void kfx_music_test(int track);
void SetSoundMasterVolume(long volume);
void kfx_harness_init(void);
void kfx_put_init(void);
void kfx_settings_load(void);
void kfx_settings_console(void);
void kfx_watch(uint32_t addr);
void *kfx_render_sprite_debug_fn_addr(void); /* engine_render.c: overwritten in a level (kfx_watch) */

/* core 1: the picture's line interrupt, and the sound mixed between lines */
static void __not_in_flash_func(core1_main)(void)
{
    kv_start(); /* the line IRQ on this core */
    while (1) {
        kfx_audio_poll();
        kv_poll();
        __wfi();
    }
}

static void cmd_stat(const char *args)
{
    (void)args;
    printf("frames %lu, SRAM free %u\n", (unsigned long)kv_frame_count(), (unsigned)frank_sram_free());
    frank_heap_report();
}

/* "args LINE": KeeperFX's command line from the next boot on (args.txt in
 * the game's directory, e.g. "-level 1 -fps"); "args" alone: none */
static void cmd_args(const char *args)
{
    while (args && *args == ' ')
        args++;
    if (!args || !*args) {
        unlink("args.txt");
        printf("args: none from the next boot\n");
        return;
    }
    FILE *f = fopen("args.txt", "w");
    if (!f) {
        printf("args: cannot write args.txt\n");
        return;
    }
    fputs(args, f);
    fputc('\n', f);
    fclose(f);
    printf("args: \"%s\" from the next boot\n", args);
}

static char args_line[128];

/* argv for kfxmain: "keeperfx" and the words of args.txt */
static int read_args(char **argv, int max)
{
    static char line[256];
    int argc = 0;
    argv[argc++] = "keeperfx";
    FILE *f = fopen("args.txt", "r");
    if (!f)
        return argc;
    if (fgets(line, sizeof(line), f)) {
        for (char *t = strtok(line, " \t\r\n"); t && argc < max - 1; t = strtok(NULL, " \t\r\n"))
            argv[argc++] = t;
    }
    fclose(f);
    argv[argc] = NULL;
    args_line[0] = 0;
    for (int i = 1; i < argc; i++) {
        size_t n = strlen(args_line);
        snprintf(args_line + n, sizeof(args_line) - n, " %s", argv[i]);
    }
    printf("args.txt:%s\n", args_line);
    return argc;
}

static void cmd_unal(const char *args)
{
    (void)args;
    kfx_unaligned_report();
}

static void cmd_profpairs(const char *args)
{
    bool on = !(args && args[0] == '0');
    frank_prof_pairs(on);
    printf("prof: %s\n", on ? "PC and LR pairs" : "PC only");
}

#if FRANK_USB_HOST
void usbhid_mouse_report(void); /* frank-sdk's hid_app.c */
static void cmd_usbmouse(const char *args)
{
    (void)args;
    usbhid_mouse_report();
}
#endif

static void cmd_kv(const char *args)
{
    (void)args;
    printf("kv: %lu frames, %lu PSRAM rows late, %lu of their words not read\n", (unsigned long)kv_frame_count(),
           (unsigned long)kv_stream_late(), (unsigned long)kv_stream_missing());
}

static void cmd_snd(const char *args)
{
    if (args && !strncmp(args, "test", 4))
        kfx_sound_test(atoi(args + 4));
    else if (args && !strncmp(args, "music", 5))
        kfx_music_test(atoi(args + 5));
    else if (args && !strncmp(args, "sfx", 3))
        SetSoundMasterVolume(atoi(args + 3));
    kfx_sound_report();
}

static void cmd_game(const char *args)
{
    (void)args;
    kfx_game_report();
}

static void cmd_sprites(const char *args)
{
    (void)args;
    kfx_sprcache_report();
}

static void cmd_allocs(const char *args)
{
    (void)args;
    kfx_heapwatch_report();
}

static void cmd_flash(const char *args)
{
    if (args && !strncmp(args, "wipe", 4))
        kfx_flash_wipe();
    if (args && !strncmp(args, "verify", 6))
        kfx_flash_verify();
    kfx_flash_report();
}

/* ---- what the welcome screen checks before the game starts ---- */
static bool have_file(const char *path)
{
    FILINFO fi;
    return f_stat(path, &fi) == FR_OK;
}

static bool sd_ok(void)
{
    /* a quick probe first: without a card the mount's retries take seconds */
    if (disk_initialize(0) & STA_NOINIT)
        return false;
    return frank_sd_mount() == FR_OK;
}

static bool have_folder(void) { return chdir(DK_DIR) == 0; }

/* the original game's files and KeeperFX's own, one of each kind */
static const char *const need[][2] = {
    {"data/bluepal.dat", "Dungeon Keeper's DATA folder (from your CD)"},
    {"data/creature.jty", "Dungeon Keeper's DATA/CREATURE.JTY (from your CD)"},
    {"sound/sound.dat", "Dungeon Keeper's SOUND folder (from your CD)"},
    {"keeperfx.cfg", "KeeperFX 1.4.0's keeperfx.cfg"},
    {"fxdata/creature.cfg", "KeeperFX 1.4.0's fxdata folder"},
    {"campgns/keeporig.cfg", "KeeperFX 1.4.0's campgns folder"},
};
static char missing_hint[200];

static bool have_data(void)
{
    for (unsigned i = 0; i < sizeof(need) / sizeof(need[0]); i++)
        if (!have_file(need[i][0])) {
            snprintf(missing_hint, sizeof(missing_hint), "/keeper/%s is missing: %s.", need[i][0], need[i][1]);
            return false;
        }
    return true;
}

/* READY, or its error screen until the card is put right (checked each second) */
static void wait_until(bool (*ready)(void), const char *title, const char *hint)
{
    if (ready())
        return;
    kfx_shell_error(title, hint);
    for (;;) {
        uint32_t until = time_us_32() + 1000000;
        while ((int32_t)(time_us_32() - until) < 0)
            (void)kfx_shell_any_key();
        if (sd_ok() && have_folder() && ready())
            break;
        if (ready == have_data)
            kfx_shell_error(title, hint); /* which file, again */
    }
    kfx_shell_welcome();
    kfx_shell_highlight("Found, going on.");
}

int main(void)
{
    {
        /* core 0's stack limit (MSPLIM), 2 KB above its bottom: the stack
         * grows down into the SRAM heap, and at a level's load it went far
         * past its 32 KB, over the font's glyphs (a line of junk where the
         * gold's digits are). Now the first push past it faults, and the
         * crash report (bootinfo) names the function. The 2 KB are the fault
         * handler's (kfx_unaligned.c lifts the limit on the way). */
        extern char __StackLimit[];
        uint32_t limit = (uint32_t)(uintptr_t)__StackLimit + 2048u;
        __asm volatile("msr msplim, %0" : : "r"(limit));
    }
    frank_init(FW_NAME, FW_VERSION);
    kfx_unaligned_init(); /* the engine's packed structs (kfx_unaligned.c) */
    kfx_watch((uint32_t)(uintptr_t)kfx_render_sprite_debug_fn_addr());
    frank_console_add("args", cmd_args, "LINE: KeeperFX's command line from the next boot (\"-level 1\"); none: cleared");
    frank_console_add("unal", cmd_unal, "unaligned accesses emulated, by PC");
    frank_console_add("profpairs", cmd_profpairs, "[0] the next prof samples PC and LR (the caller of a leaf)");
    kfx_harness_init();
    kfx_put_init();
    kfx_settings_console();
#if FRANK_USB_HOST
    frank_console_add("usbmouse", cmd_usbmouse, "the USB mice's reports so far");
#endif
    frank_console_add("kv", cmd_kv, "the picture: frames, PSRAM rows late");
    frank_console_add("snd", cmd_snd, "[test N | music N | sfx VOL]: the sound: voices, samples played, the music, the output");
    frank_console_add("game", cmd_game, "the game turn and state");
    frank_console_add("sprites", cmd_sprites, "the creature sprite cache");
    frank_console_add("allocs", cmd_allocs, "the live heap blocks of 16 KB and more");
    frank_console_add("stat", cmd_stat, "frames shown and the heaps");
    frank_console_add("flash", cmd_flash, "the game files mirrored in the flash; 'flash wipe' forgets them");

    kv_init();
    frank_launch_core1(core1_main);

    kfx_shell_welcome();
    kfx_shell_printf("Dungeon Keeper on the FRANK %s: KeeperFX 1.4.0, the 640x480 menus, the game at 320x200.", DK_BOARD);
    frank_input_init();
    kfx_shell_printf("RP2350 at %lu MHz, %u KB of PSRAM.", (unsigned long)(clock_get_hz(clk_sys) / 1000000),
                     (unsigned)(frank_psram_size() >> 10));
    frank_watchdog_start(8000); /* level loads read for seconds; _read feeds it */
    wait_until(sd_ok, "NO SD CARD", "Insert a microSD card with Dungeon Keeper in /keeper.");
    kfx_shell_printf("microSD card: %s.", frank_sd_driver());
    wait_until(have_folder, "NO GAME FOLDER",
               "The card has no /keeper folder. Put a KeeperFX 1.4.0 installation there, with your Dungeon "
               "Keeper CD's files beside it (DATA, LDATA, LEVELS, SOUND).");
    wait_until(have_data, "NO GAME DATA", missing_hint);
    kfx_shell_printf("Game files in %s.", DK_DIR);
    kfx_settings_load(); /* frank.cfg: the mouse (kfx_settings.c, F12) */
    if (!have_file("sound/sound.fdk"))
        kfx_shell_warn("No sound: run tools/convert_sound.py on the card's /keeper once.");
    else
        kfx_shell_printf("Sound banks converted.");
    if (!have_file("music/keeper02.fdm"))
        kfx_shell_warn("No music: tools/extract_music.py makes it from your CD image.");
    else
        kfx_shell_printf("The CD's music found.");
    frank_boot_ok();

#ifdef DK_VIDEO_TEST
    /* the picture alone: bars at 320x200, then at 640x480 from PSRAM */
    {
        static uint8_t test[320 * 200] __attribute__((aligned(4)));
        uint8_t pal[256 * 3];
        for (int i = 0; i < 256; i++) {
            pal[3 * i] = (uint8_t)((i & 0xE0));
            pal[3 * i + 1] = (uint8_t)((i & 0x1C) << 3);
            pal[3 * i + 2] = (uint8_t)((i & 0x03) << 6);
        }
        for (int y = 0; y < 200; y++)
            for (int x = 0; x < 320; x++)
                test[y * 320 + x] = (uint8_t)(x * 8 / 320 * 32 + y / 25);
        kv_set_palette(pal, 3);
        kv_set_source(test, 320, 200);
        printf("video test: 320x200 bars\n");
        for (int t = 0; t < 400; t++) {
            frank_watchdog_feed();
            frank_console_poll(NULL, NULL);
            sleep_ms(50);
        }
        /* 640 wide from SRAM (the test frame as 640x100) */
        kv_set_source(test, 640, 100);
        printf("video test: 640x100 from SRAM\n");
        for (int t = 0; t < 400; t++) {
            frank_watchdog_feed();
            frank_console_poll(NULL, NULL);
            sleep_ms(50);
        }
        uint8_t *big = frank_psram_malloc(640 * 480);
        if (big) {
            for (int y = 0; y < 480; y++)
                for (int x = 0; x < 640; x++)
                    big[y * 640 + x] = (uint8_t)(x * 8 / 640 * 32 + y / 60);
            kv_set_source(big, 640, 480);
            printf("video test: 640x480 bars from PSRAM\n");
            for (int t = 0; t < 600; t++) {
                frank_watchdog_feed();
                frank_console_poll(NULL, NULL);
                sleep_ms(50);
            }
        }
    }
#endif

    static char *argv[16];
    int argc = read_args(argv, 16);
    if (argc > 1)
        kfx_shell_printf("Options (args.txt):%s", args_line);
    kfx_shell_highlight("Starting Dungeon Keeper...");
    while (kfx_shell_shown_ms() < 2500) /* the welcome stays a moment */
        (void)kfx_shell_any_key();
    kfx_shell_handover();
    int rc = kfxmain(argc, argv);
    printf("kfxmain returned %d\n", rc);
    kfx_heapwatch_report();
    kfx_unaligned_report();
    /* the game is over: quit from its menu, or it gave up */
    if (rc == 0 && !kfx_last_error[0])
        frank_reboot(false);
    kfx_shell_error("THE GAME STOPPED", kfx_last_error[0] ? kfx_last_error : "It returned without saying why.");
    kfx_shell_printf("Press a key to restart.");
    while (!kfx_shell_any_key())
        tight_loop_contents();
    frank_reboot(false);
}
