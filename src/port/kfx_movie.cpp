/*
 * frank-dk1 — the game's films (play_smk, bflib_fmvids.h): the CD's Smacker
 * files (the intro, the EA and Bullfrog logos, the outro) decoded on the
 * board as they are read from the card, with libsmackerdec
 * (third_party/libsmackerdec, as frank-diablo plays Diablo's).
 *
 * The films are 320x200 (the logos' 640x240): drawn into the menus' 640x480
 * screen at the largest whole scale that fits, centred, and shown as the
 * menus are, a frame at the film's own rate; the palette as each frame sets
 * it. The sound (22050 Hz) goes to the mixer through kfx_sound.c's PCM
 * stream. A key or a mouse button stops a film (unless the caller says not).
 *
 * The decoder's Huffman tables (1.8 MB for the intro, 900 KB of it in one
 * piece) do not fit the heap: they go into the game structure's room past
 * its land map, as the land view's files do (front_landview.c, marked
 * frank-dk1): the things, the navigation map and the map, unused outside a
 * level and set anew when one loads; the films play outside levels. What a
 * film used is zeroed after it, as the engine left it (cleared): at boot it
 * goes on to walk the things there, and took the tables' bytes for lights.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "pre_inc.h"
#include "globals.h"
#include "bflib_basics.h"
#include "bflib_video.h"
#include "bflib_fmvids.h"
#include "game_legacy.h"
#include "kfx_sound.h"
#include "frank/input.h"
#include "frank/platform.h"
#include "pico/stdlib.h"
#include "SmackerDecoder.h"
#include <new>
#include "post_inc.h"

extern "C" void kfx_music_pause(bool on); /* kfx_sound.c */

/* the arena given back: zeroed as the engine left it */
static void arena_done(void)
{
    size_t used = smk_arena_used();
    if (used)
        memset(&game.land_map_start, 0, used);
    smk_arena_set(NULL, 0);
}

extern "C" volatile bool kfx_injected_key; /* fsdl2.c: the test harness's keys */

static bool user_stop(void)
{
    frank_input_poll();
    bool stop = kfx_injected_key;
    kfx_injected_key = false;
    frank_key_t k;
    while (frank_input_key(&k))
        if (k.down)
            stop = true;
    int dx, dy, wh;
    uint8_t mb;
    static uint8_t last;
    if (frank_input_mouse(&dx, &dy, &wh, &mb)) {
        if (mb & ~last)
            stop = true;
        last = mb;
    }
    return stop;
}

extern "C" TbBool play_smk(const char *filename, int flags)
{
    SDL_RWops *rw = SDL_RWFromFile(filename, "rb");
    if (!rw) {
        WARNLOG("Film %s: cannot open it", filename);
        return false;
    }
    /* the tables' arena: the game structure from its land map to the
     * computer players' data (front_landview.c's room) */
    smk_arena_set(&game.land_map_start,
                  (size_t)((unsigned char *)&game.computer_task - &game.land_map_start));
    SmackerHandle h = {};
    try {
        h = Smacker_Open(rw); /* its Huffman tables: a megabyte for the intro */
    } catch (const std::bad_alloc &) {
        WARNLOG("Film %s: no memory for its tables, skipped", filename);
        arena_done();
        return false;
    }
    if (!h.isValid) {
        WARNLOG("Film %s: not a Smacker file the board reads", filename);
        arena_done();
        return false;
    }
    uint32_t w = 0, hgt = 0;
    Smacker_GetFrameSize(h, w, hgt);
    const uint32_t frames = Smacker_GetNumFrames(h);
    float fps = Smacker_GetFrameRate(h);
    if (fps <= 1.0f || fps > 60.0f)
        fps = 15.0f;
    const int sw = lbDisplay.PhysicalScreenWidth, sh = lbDisplay.PhysicalScreenHeight;
    int scale = (int)(sw / (int)w) < (int)(sh / (int)hgt) ? sw / (int)w : sh / (int)hgt;
    if (scale < 1)
        scale = 1;
    int ox = (sw - (int)w * scale) / 2, oy = (sh - (int)hgt * scale) / 2;
    uint8_t *frame = (uint8_t *)malloc(w * hgt);
    /* the sound: the first track, 16-bit */
    bool sound = !(flags & SMK_NoSound) && Smacker_GetNumAudioTracks(h) > 0;
    SmackerAudioInfo ai = {};
    int16_t *pcm = NULL;
    if (sound) {
        ai = Smacker_GetAudioTrackDetails(h, 0);
        sound = ai.bitsPerSample == 16 && ai.nChannels >= 1 && ai.nChannels <= 2 && ai.idealBufferSize > 0;
        if (sound)
            pcm = (int16_t *)malloc(ai.idealBufferSize);
        sound = pcm != NULL;
    }
    if (!frame) {
        free(pcm);
        Smacker_Close(h);
        arena_done();
        WARNLOG("Film %s: no memory for its %lux%lu frame", filename, (unsigned long)w, (unsigned long)hgt);
        return false;
    }
    JUSTLOG("Film %s: %lux%lu, %lu frames at %d.%d fps%s", filename, (unsigned long)w, (unsigned long)hgt,
            (unsigned long)frames, (int)fps, (int)(fps * 10) % 10, sound ? ", with sound" : "");
    kfx_music_pause(true);
    if (sound)
        kfx_pcm_start(ai.sampleRate);
    (void)user_stop(); /* what was pressed before it does not stop it */
    LbScreenLock();
    LbScreenClear(0);
    LbScreenUnlock();
    const uint32_t frame_us = (uint32_t)(1000000.0f / fps);
    uint32_t next = time_us_32();
    uint8_t pal[768];
    bool stopped = false;
    for (uint32_t n = 0; n < frames && !stopped; n++) {
        if (n > 0)
            Smacker_GetNextFrame(h);
        if (sound) {
            uint32_t bytes = Smacker_GetAudioData(h, 0, pcm);
            kfx_pcm_write(pcm, bytes / (2 * ai.nChannels), (int)ai.nChannels);
        }
        if (n == 0 || Smacker_DidPaletteChange(h)) {
            Smacker_GetPalette(h, pal);
            for (int i = 0; i < 768; i++)
                pal[i] >>= 2; /* the engine's palettes are 6-bit */
            LbPaletteSet(pal);
        }
        Smacker_GetFrame(h, frame);
        LbScreenLock();
        uint8_t *scr = lbDisplay.WScreen;
        const int pitch = lbDisplay.GraphicsScreenWidth;
        if (scr) {
            for (uint32_t y = 0; y < hgt; y++) {
                const uint8_t *src = frame + y * w;
                uint8_t *dst = scr + (oy + (int)y * scale) * pitch + ox;
                if (scale == 1) {
                    memcpy(dst, src, w);
                } else {
                    for (uint32_t x = 0; x < w; x++)
                        memset(dst + x * scale, src[x], (size_t)scale);
                    for (int r = 1; r < scale; r++)
                        memcpy(dst + r * pitch, dst, w * scale);
                }
            }
        }
        LbScreenUnlock();
        LbScreenSwap();
        /* the frame's time, the console and the watchdog meanwhile */
        next += frame_us;
        do {
            frank_watchdog_feed();
            frank_console_poll(NULL, NULL);
            if (!(flags & SMK_NoStopOnUserInput) && user_stop())
                stopped = true;
        } while (!stopped && (int32_t)(time_us_32() - next) < 0);
        if ((int32_t)(time_us_32() - next) > (int32_t)(4 * frame_us))
            next = time_us_32(); /* far behind (the card was slow): no rush to catch up */
    }
    /* the sound's tail plays out, unless stopped */
    while (sound && !stopped && kfx_pcm_buffered() > 0) {
        frank_watchdog_feed();
        if (!(flags & SMK_NoStopOnUserInput) && user_stop())
            stopped = true;
    }
    if (sound)
        kfx_pcm_stop();
    kfx_music_pause(false);
    free(pcm);
    free(frame);
    Smacker_Close(h);
    arena_done();
    JUSTLOG("Film %s: %s", filename, stopped ? "stopped" : "done");
    return true;
}
