/*
 * frank-dk1 — what the firmware's menus change in the game: its two volumes,
 * as its own sliders do.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "pre_inc.h"
#include "bflib_basics.h"
#include "bflib_sndlib.h"
#include "config_settings.h"
#include "frontend.h"
#include "post_inc.h"

/* the volumes (0..255) as the game's sliders show them: the slider's square
 * (frontmenu_options.c, make_audio_slider_nonlinear), in ten steps */
static int vol_of(int step) { return step * step * 255 / 100; }

static int vol10(int v)
{
    int best = 0;
    for (int i = 1; i <= 10; i++)
        if (abs(vol_of(i) - v) < abs(vol_of(best) - v))
            best = i;
    return best;
}

/* WHICH 0 the music, 1 the sounds: set to V (0..10) unless it is negative,
 * and returned; 2: the game's settings saved */
int kfx_volume(int which, int v)
{
    if (which == 2) {
        save_settings();
        return 0;
    }
    if (which == 0) {
        if (v >= 0) {
            settings.music_volume = vol_of(v);
            set_music_volume(settings.music_volume);
        }
        return vol10(settings.music_volume);
    }
    if (v >= 0) {
        settings.sound_volume = vol_of(v);
        SetSoundMasterVolume(settings.sound_volume);
    }
    return vol10(settings.sound_volume);
}
