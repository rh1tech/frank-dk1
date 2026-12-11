/*
 * frank-dk1 — the board's settings (F12, in the menus or in a level; as
 * frank-war2's): the mouse's speed and its up and down, the music's and the
 * sound's volume, the sound's output (HDMI or the I2S DAC), a restart. Drawn with the game's own resources over its
 * frame: its ornate dialog box (gui_draw.c, from the game's button sprites)
 * and its fonts (the menus' or the game's, whichever the mode has loaded),
 * the pointer its own; the game waits meanwhile, the music plays on.
 *
 * The board's settings are kept in /keeper/frank.cfg ("mouse=50",
 * "mouseinvert=0", "output=hdmi"); the volumes are the game's own
 * (settings.dat).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "pre_inc.h"
#include "globals.h"
#include "bflib_basics.h"
#include "bflib_video.h"
#include "bflib_vidraw.h"
#include "bflib_sprite.h"
#include "bflib_sprfnt.h"
#include "bflib_sndlib.h"
#include "bflib_mouse.h"
#include "config_settings.h"
#include "frontend.h"
#include "gui_draw.h"
#include "frank/video.h"
#include "frank/input.h"
#include "frank/platform.h"
#include "kfx_sound.h"
#include "pico/stdlib.h"
#include "post_inc.h"

extern int kfx_mouse_speed, kfx_mouse_invert; /* fsdl2.c */
void kfx_present(void);                       /* fsdl2.c */

#define CFG "frank.cfg"

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

void kfx_settings_load(void)
{
    /* the I2S DAC by default where the board has one: with the sound off
     * HDMI the picture is plain DVI, which every monitor shows (frank-sdk) */
    kfx_audio_set_output(kfx_audio_has_i2s());
    FILE *f = fopen(CFG, "r");
    if (!f)
        return;
    char line[64];
    int v;
    while (fgets(line, sizeof(line), f)) {
        if (sscanf(line, "mouse=%d", &v) == 1)
            kfx_mouse_speed = clampi(v, 10, 200);
        if (sscanf(line, "mouseinvert=%d", &v) == 1)
            kfx_mouse_invert = v != 0;
        if (!strncmp(line, "output=", 7))
            kfx_audio_set_output(!strncmp(line + 7, "i2s", 3));
    }
    fclose(f);
}

static void save(void)
{
    FILE *f = fopen(CFG, "w");
    if (f) {
        fprintf(f, "mouse=%d\nmouseinvert=%d\noutput=%s\n", kfx_mouse_speed, kfx_mouse_invert,
                kfx_audio_output_i2s() ? "i2s" : "hdmi");
        fclose(f);
    }
    save_settings(); /* the volumes, the game's own file */
}

/* DEL held at power-on (frank-sdk: plain DVI this boot, no HDMI sound): the
 * sound to the I2S DAC, saved, so the next boots start in DVI too */
void kfx_settings_dvi_check(void)
{
    static bool done;
    if (done || !frank_video_dvi_forced())
        return;
    done = true;
    if (kfx_audio_output_i2s() || !kfx_audio_has_i2s())
        return;
    kfx_audio_set_output(true);
    save();
    printf("sound: DEL at power-on: the I2S DAC, saved\n");
}

/* ---- the window ---- */
enum { I_MOUSE, I_INVERT, I_MUSIC, I_SOUND, I_OUTPUT, I_BACK, I_RESTART, I_COUNT };
static const char *const label[I_COUNT] = {"Mouse speed", "Mouse up and down", "Music volume", "Sound volume",
                                           "Sound output", "Back to the game", "Restart the board"};
/* the restart asked once: a second activation within 3 s restarts */
static uint32_t restart_armed_us;
static bool restart_armed(void) { return restart_armed_us && time_us_32() - restart_armed_us < 3000000u; }

/* the volumes (0..255) as the game's own sliders show them: the slider's
 * square (frontmenu_options.c, make_audio_slider_nonlinear), in ten steps */
static int vol_of(int step) { return step * step * 255 / 100; }
static int vol10(int v)
{
    int best = 0;
    for (int i = 1; i <= 10; i++)
        if (abs(vol_of(i) - v) < abs(vol_of(best) - v))
            best = i;
    return best;
}

static void value(int item, char *out, size_t n)
{
    switch (item) {
    /* the game's own font (in a level) has no per cent sign */
    case I_MOUSE: snprintf(out, n, lbDisplay.PhysicalScreenWidth >= 640 ? "%d%%" : "%d", kfx_mouse_speed); break;
    case I_INVERT: snprintf(out, n, "%s", kfx_mouse_invert ? "Inverted" : "Normal"); break;
    case I_MUSIC: snprintf(out, n, "%d", vol10(settings.music_volume)); break;
    case I_SOUND: snprintf(out, n, "%d", vol10(settings.sound_volume)); break;
    case I_OUTPUT:
        snprintf(out, n, "%s", kfx_audio_output_i2s() ? "I2S DAC" : kfx_audio_has_i2s() ? "HDMI" : "HDMI only");
        break;
    default: out[0] = 0; break;
    }
}

static void change(int item, int dir)
{
    switch (item) {
    case I_MOUSE:
        kfx_mouse_speed = clampi(kfx_mouse_speed + 10 * dir, 10, 200);
        break;
    case I_INVERT:
        kfx_mouse_invert = !kfx_mouse_invert;
        break;
    case I_MUSIC:
        settings.music_volume = vol_of(clampi(vol10(settings.music_volume) + dir, 0, 10));
        set_music_volume(settings.music_volume);
        break;
    case I_SOUND:
        settings.sound_volume = vol_of(clampi(vol10(settings.sound_volume) + dir, 0, 10));
        SetSoundMasterVolume(settings.sound_volume);
        break;
    case I_OUTPUT:
        kfx_audio_set_output(!kfx_audio_output_i2s());
        break;
    default:
        break;
    }
}

/* the layout in this mode's pixels */
static int sw, sh, bx, by, bw, bh, row_y0, row_h, col_val;
static int arrow_w, val_span; /* a value's < and > (clickable): their width, and from < to > */
static const struct TbSpriteSheet *font, *font_hi;
static uint8_t box_dark, box_dark2; /* the menus' box: its colours in their palette */

/* the colour of the palette in use nearest to R G B */
static uint8_t nearest(int r, int g, int b)
{
    unsigned char *p = lbDisplay.Palette;
    int best = 0, bd = 1 << 30;
    for (int i = 0; p && i < 256; i++) {
        int dr = p[3 * i] * 4 - r, dg = p[3 * i + 1] * 4 - g, db = p[3 * i + 2] * 4 - b; /* 6-bit entries */
        int d = dr * dr + dg * dg + db * db;
        if (d < bd) {
            bd = d;
            best = i;
        }
    }
    return (uint8_t)best;
}

static void layout(void)
{
    sw = lbDisplay.PhysicalScreenWidth;
    sh = lbDisplay.PhysicalScreenHeight;
    bool big = sw >= 640;
    /* the menus' fonts, or the game's */
    /* in a level: the panel's font for every row (font_sprites is dark,
     * unreadable on the box); the row chosen is marked > < */
    font = big ? frontend_font[1] : winfont;
    font_hi = big ? frontend_font[2] : winfont;
    if (!font)
        font = font_hi ? font_hi : winfont;
    if (!font_hi)
        font_hi = font;
    bw = big ? 440 : 260;
    row_h = big ? 30 : 16;
    bh = (big ? 70 : 38) + I_COUNT * row_h;
    bx = (sw - bw) / 2;
    by = (sh - bh) / 2;
    row_y0 = by + (big ? 54 : 28);
    col_val = bx + bw * 60 / 100;
    arrow_w = big ? 24 : 12;
    val_span = bx + bw - (big ? 24 : 10) - col_val; /* > at the box's right edge */
    box_dark = nearest(34, 24, 16);
    box_dark2 = nearest(48, 34, 22);
}

static void draw(int sel, int mx, int my)
{
    LbScreenLock();
    LbScreenSetGraphicsWindow(0, 0, sw, sh);
    LbTextSetWindow(0, 0, sw, sh);
    lbDisplay.DrawFlags = 0;
    int units = sw >= 640 ? 16 : 8; /* the box's sprites are the 640 ones' size */
    if (sw >= 640) {
        /* the menus: the game's stone pattern (gui_slab) is in the game's
         * palette, noise in the menus'; a dark fill of the menus' own
         * colours instead, the ornate frame over it */
        for (int y = by; y < by + bh; y++)
            for (int x = bx; x < bx + bw; x++)
                lbDisplay.WScreen[y * lbDisplay.GraphicsScreenWidth + x] =
                    ((x * 7 + y * 13) ^ (x >> 2) * (y >> 1)) % 11 ? box_dark : box_dark2;
        draw_ornate_slab_outline64k(bx, by, units, bw, bh);
    } else {
        draw_ornate_slab64k(bx, by, units, bw, bh);
    }
    LbTextSetFont(font_hi);
    const char *title = "Board settings";
    LbTextDraw(bx + (bw - LbTextStringWidth(title)) / 2, by + (sw >= 640 ? 16 : 8), title);
    for (int i = 0; i < I_COUNT; i++) {
        int y = row_y0 + i * row_h;
        LbTextSetFont(i == sel ? font_hi : font);
        const char *pre = i == sel ? "> " : "  ";
        char text[48];
        snprintf(text, sizeof(text), "%s%s", pre,
                 i == I_RESTART && restart_armed() ? "Click again to restart" : label[i]);
        LbTextDraw(bx + (sw >= 640 ? 24 : 10), y, text);
        char v[24];
        value(i, v, sizeof(v));
        if (v[0]) {
            /* < value >: the arrows lower and raise it with a click */
            LbTextDraw(col_val, y, "<");
            LbTextDraw(col_val + (val_span - LbTextStringWidth(v)) / 2, y, v);
            LbTextDraw(col_val + val_span - LbTextStringWidth(">"), y, ">");
        }
    }
    /* the pointer: the game's own sprite, placed by its hot spot as the
     * engine places it (else the arrow points rows away from the click) */
    if (lbDisplay.MouseSprite) {
        int32_t hx = 0, hy = 0;
        GetPointerHotspot(&hx, &hy);
        LbSpriteDraw(mx - hx, my - hy, lbDisplay.MouseSprite);
    }
    LbScreenUnlock();
}

static int row_at(int my)
{
    if (my < row_y0)
        return -1;
    int r = (my - row_y0) / row_h;
    return r < I_COUNT ? r : -1;
}

/* "settings" on the console: the window opened (at the next frame), or closed */
static volatile bool console_close;
void kfx_settings_open(void); /* fsdl2.c */
static bool shown_now;

static void cmd_settings(const char *args)
{
    (void)args;
    if (shown_now)
        console_close = true;
    else
        kfx_settings_open();
}

void kfx_settings_console(void)
{
    frank_console_add("settings", cmd_settings, "the board's settings window opened, or closed (F12)");
}

void kfx_settings_run(void)
{
    layout();
    if (!font || !button_sprites)
        return;
    /* the frame as the game drew it, restored under each redraw and at the end */
    size_t n = (size_t)sw * (size_t)sh;
    LbScreenLock();
    uint8_t *screen = lbDisplay.WScreen;
    LbScreenUnlock();
    if (!screen)
        return;
    uint8_t *backup = malloc(n);
    if (backup)
        memcpy(backup, screen, n);
    struct TbSpriteSheet *font_was = (struct TbSpriteSheet *)lbFontPtr;
    unsigned short flags_was = lbDisplay.DrawFlags;
    int sel = 0, mx = sw / 2, my = sh / 2, rx = 0, ry = 0;
    uint8_t buttons = 0;
    bool done = false, restart = false, dirty = true;
    printf("settings: open\n");
    restart_armed_us = 0;
    shown_now = true;
    console_close = false;
    while (!done) {
        if (console_close)
            done = true;
        frank_watchdog_feed();
        frank_console_poll(NULL, NULL);
        kfx_music_poll();
        frank_input_poll();
        frank_key_t k;
        while (frank_input_key(&k)) {
            if (!k.down)
                continue;
            dirty = true;
            switch (k.key) {
            case 0x52: sel = (sel + I_COUNT - 1) % I_COUNT; break;   /* up */
            case 0x51: sel = (sel + 1) % I_COUNT; break;             /* down */
            case 0x50: change(sel, -1); break;                       /* left */
            case 0x4F: change(sel, +1); break;                       /* right */
            case 0x29: case 0x45: done = true; break;                /* esc, F12 */
            case 0x28: case 0x2C: case 0x58:                         /* return, space, keypad enter */
                if (sel == I_BACK)
                    done = true;
                else if (sel == I_RESTART) {
                    if (restart_armed())
                        done = restart = true;
                    else
                        restart_armed_us = time_us_32() | 1;
                } else
                    change(sel, +1);
                break;
            default: dirty = false; break;
            }
        }
        int dx, dy, wh;
        uint8_t mb;
        if (frank_input_mouse(&dx, &dy, &wh, &mb)) {
            if (!kfx_mouse_invert)
                dy = -dy;
            rx += dx * kfx_mouse_speed;
            ry += dy * kfx_mouse_speed;
            mx = clampi(mx + rx / 100, 0, sw - 1);
            my = clampi(my + ry / 100, 0, sh - 1);
            rx %= 100;
            ry %= 100;
            int r = row_at(my);
            if (r >= 0 && mx >= bx && mx < bx + bw)
                sel = r;
            bool left = (mb & 1) && !(buttons & 1), right = (mb & 2) && !(buttons & 2);
            if ((left || right) && r >= 0 && mx >= bx && mx < bx + bw) {
                if (r == I_BACK) {
                    if (left)
                        done = true;
                } else if (r == I_RESTART) {
                    if (left) {
                        if (restart_armed())
                            done = restart = true;
                        else
                            restart_armed_us = time_us_32() | 1;
                    }
                } else if (mx >= col_val && mx < col_val + arrow_w) {
                    change(r, -1); /* the < */
                } else if (mx >= col_val + val_span - arrow_w && mx < col_val + val_span + arrow_w) {
                    change(r, +1); /* the > */
                } else {
                    change(r, left ? +1 : -1); /* elsewhere on the row: left up, right down */
                }
            }
            if (wh)
                change(sel, wh > 0 ? +1 : -1);
            buttons = mb;
            dirty = true;
        }
        if (dirty && !done) {
            if (backup)
                memcpy(screen, backup, n);
            draw(sel, mx, my);
            kfx_present();
            dirty = false;
        }
        sleep_ms(5);
    }
    shown_now = false;
    save();
    printf("settings: mouse %d%%%s, music %d, sound %d\n", kfx_mouse_speed, kfx_mouse_invert ? " inverted" : "",
           (int)settings.music_volume, (int)settings.sound_volume);
    if (restart)
        frank_reboot(false);
    if (backup) {
        memcpy(screen, backup, n);
        free(backup);
    }
    LbTextSetFont(font_was);
    lbDisplay.DrawFlags = flags_was;
}
