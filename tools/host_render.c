/*
 * frank-dk1 — the menu screens rendered on the desktop, through the same
 * drawing code as the firmware, to PPM files (tools/host_render.sh makes
 * PNGs of them). $SHOT: a picture of the game, 320x200 PPM, for the paused menu.
 *
 *   host_render OUT_DIR
 *
 * FN_PIO=1 shows the colours of the PIO output (the DC-balanced levels).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ui/ingame.h"
#include "ui/settings_ui.h"
#include "ui/ui_core.h"
#include "ui/welcome.h"

/* ---- ui_hal on the desktop ---- */

static uint8_t fb[UI_SCREEN_W * UI_SCREEN_H], frame_mem[UI_SCREEN_W * UI_SCREEN_H];
static uint32_t pal_shown[256];
static uint32_t ms;
static int pio;
static const char *out_dir;

/* a scripted run: buttons held over frames, the screen saved at others */
typedef struct {
    int frame;
    uint32_t buttons;   /* held from this frame on */
    const char *dump;   /* or the screen saved as this */
} step_t;
static const step_t *script;
static int frame;
static uint32_t held_now;

static void write_ppm(const char *name) {
    char p[512];
    snprintf(p, sizeof p, "%s/%s%s.ppm", out_dir, name, pio ? "_pio" : "");
    FILE *f = fopen(p, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", UI_SCREEN_W, UI_SCREEN_H);
    for (int i = 0; i < UI_SCREEN_W * UI_SCREEN_H; i++) {
        const uint32_t c = ui_hal_quantize(pal_shown[fb[i]]);
        fputc((int)(c >> 16 & 255), f), fputc((int)(c >> 8 & 255), f), fputc((int)(c & 255), f);
    }
    fclose(f);
    printf("%s\n", p);
}

uint8_t *ui_hal_frame(void) { return frame_mem; }
void ui_hal_put(int x, int y, int w, const uint8_t *src) { memcpy(fb + y * UI_SCREEN_W + x, src, (size_t)w); }
void ui_hal_wait_vblank(void) {
    ms += 16;
    frame++;
    for (const step_t *st = script; st && st->frame >= 0; st++) {
        if (st->frame != frame) continue;
        if (st->dump) write_ppm(st->dump);
        else held_now = st->buttons;
    }
}
void ui_hal_pace(void) {}
void ui_hal_palette(const uint32_t *rgb) { memcpy(pal_shown, rgb, sizeof pal_shown); }
uint32_t ui_hal_ms(void) { return ms; }
uint32_t ui_hal_buttons(void) { return held_now; }
bool ui_hal_kbd_hints(void) { return getenv("KBD") != NULL; }
bool ui_hal_text_crisp(void) { return getenv("CVBS") != NULL; }
bool ui_hal_mouse(int *x, int *y, uint32_t *b) { return (void)x, (void)y, (void)b, false; }
void ui_hal_audio(const int16_t *s, int n) { (void)s, (void)n; }
int ui_hal_char(void) { return 0; }
int ui_hal_key_pressed(void) { return 0; }
bool ui_hal_key_held(uint8_t k) { (void)k; return false; }
uint32_t ui_hal_pad_raw(int d, int p) { (void)d, (void)p; return 0; }
uint32_t ui_hal_quantize(uint32_t c) {
    uint32_t out = 0;
    for (int sh = 0; sh <= 16; sh += 8) {
        int v = (c >> sh) & 255;
        v = pio ? ui_balanced_level(v) : (v >> 3) * 255 / 31;
        out |= (uint32_t)v << sh;
    }
    return out;
}

static void run(const step_t *s) {
    script = s;
    frame = 0;
    held_now = 0;
}

/* ---- a settings page to look at (the firmware's are src/port/kfx_ui.c's) ---- */

static int v_scan = 3, v_fps = 1, v_speed = 5, v_dir;
static const char *const dir_opts[] = {"Normal", "Inverted"};
static const si_item_t picture[] = {
    {"Scan lines", SI_INT, 0, 10, .var = &v_scan,
     .help = "An old monitor's look in the dungeon: how dark each second line of the picture is. 0: none."},
    {"FPS counter", SI_BOOL, .var = &v_fps, .help = "Pictures a second, top right, in the dungeon."},
};
static const si_item_t mouse[] = {
    {"Speed", SI_INT, 1, 20, .var = &v_speed, .help = "How far the hand goes for the pointer's way across the screen."},
    {"Up and down", SI_RADIO, 0, 1, dir_opts, .var = &v_dir, .help = "Inverted: for a mouse that goes the wrong way."},
};
static const si_cat_t cats[] = {
    {"Picture", picture, 2, NULL}, {"Sound", picture, 2, NULL}, {"Mouse", mouse, 2, NULL}, {"System", picture, 2, NULL},
};

int main(int argc, char **argv) {
    out_dir = argc > 1 ? argv[1] : ".";
    pio = getenv("FN_PIO") != NULL;
    ui_init();

    static const step_t s_welcome[] = {{40, 0, "welcome"}, {150, 0, "welcome_2"}, {165, UI_BTN_A, NULL}, {-1, 0, NULL}};
    run(s_welcome);
    welcome_run("M2", "2.00", "504 / 126 / 126 MHz", NULL);

    static const step_t s_settings[] = {
        {30, UI_BTN_A, NULL}, {32, 0, NULL}, {34, UI_BTN_DOWN, NULL}, {36, 0, NULL}, {60, 0, "settings"},
        {62, UI_BTN_B, NULL}, {64, 0, NULL}, {66, UI_BTN_B, NULL}, {68, 0, NULL}, {-1, 0, NULL}};
    run(s_settings);
    static const settings_ui_ctx_t ctx = {.board = "M2", .version = "2.00", .cats = cats, .ncats = 4};
    settings_ui_run(&ctx, 0);

    static uint8_t shot[320 * 200], rgb[256][3];
    FILE *f = getenv("SHOT") ? fopen(getenv("SHOT"), "rb") : NULL;
    int n = 1, c[3];
    if (f && fscanf(f, "P6 %*d %*d %*d") == 0 && fgetc(f) != EOF)
        for (int i = 0; i < 320 * 200; i++) {
            for (int k = 0; k < 3; k++) c[k] = fgetc(f);
            int j = 1;
            while (j < n && (rgb[j][0] != c[0] || rgb[j][1] != c[1] || rgb[j][2] != c[2])) j++;
            if (j == n && n < 256) rgb[n][0] = (uint8_t)c[0], rgb[n][1] = (uint8_t)c[1], rgb[n++][2] = (uint8_t)c[2];
            shot[i] = (uint8_t)(j < 256 ? j : 0);
        }
    if (f) fclose(f);
    static const step_t s_ingame[] = {{30, 0, "ingame"}, {32, UI_BTN_B, NULL}, {-1, 0, NULL}};
    run(s_ingame);
    const ingame_ctx_t ic = {.shot = shot, .w = 320, .h = 200, .rgb = (const uint8_t (*)[3])rgb};
    ingame_menu(&ic);
    return 0;
}
