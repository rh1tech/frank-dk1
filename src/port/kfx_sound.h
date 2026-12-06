/*
 * frank-dk1 — the sound mixer's side for the board (kfx_sound.c).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* core 1, as often as it can: mixes the voices into frank_audio's ring */
void kfx_audio_poll(void);

/* core 0: the mixer off the flash and the PSRAM (flash writes); waits for it */
void kfx_audio_hold(bool on);

/* the output: HDMI, or the board's I2S DAC (where it has one) */
bool kfx_audio_has_i2s(void);
bool kfx_audio_output_i2s(void);
void kfx_audio_set_output(bool i2s);

/* a film's sound (kfx_movie.cpp): 16-bit PCM at RATE into the mix */
void kfx_pcm_start(uint32_t rate);
void kfx_pcm_write(const int16_t *pcm, uint32_t frames, int channels);
uint32_t kfx_pcm_room(void);
uint32_t kfx_pcm_buffered(void);
void kfx_pcm_stop(void);

/* core 0, every frame: the music's ring topped up from the card */
void kfx_music_poll(void);

#ifdef __cplusplus
}
#endif
