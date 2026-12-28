/*
 * frank-dk1 — the picture: 640x480@60 on HDMI (HSTX, psx_video), from an
 * 8-bit frame through a 256-colour palette, converted line by line on
 * core 1. The frame is the game's own size: 640x480 (the frontend) shown
 * 1:1, 640x400 (hi-res game) 1:1 between black bands, 320x200 (the game's
 * low-res) or 320x240 doubled each way.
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

/* KV_PIO (CMakeLists.txt): HDMI from the PIO, not the HSTX (Z0) */
#ifndef KV_PIO
#define KV_PIO 0
#endif

#define KV_OUT_W 640
#define KV_OUT_H 480

/* psx_video up (640x480), the line callback set; then kv_start on core 1 */
void kv_init(void);
void kv_start(void); /* core 1: the line IRQ lives there */
void kv_poll(void);  /* core 1's main loop: a split frame's PSRAM rows read ahead */

/* What is scanned out from the next frame on: a w x h 8-bit frame (pitch w).
 * w 640: shown 1:1, or each row twice when h <= 240; w 320: each pixel 2x2.
 * h is centred in the 480 lines. The frame must be in SRAM. */
void kv_set_source(const uint8_t *frame, int w, int h);

/* A 640 x h frame shown in two halves: its even rows (640 x h/2) in SRAM,
 * its odd rows (the same) in PSRAM, read past the XIP cache: written only
 * through kv_uncached(), its range cleaned from the cache once before
 * (xip_cache_clean_range, then invalidate). Core 1 reads each PSRAM row
 * during the lines before it; what it could not read in time, or anything
 * while the flash is written, shows the even row above. */
void kv_set_source_split(const uint8_t *even, const uint8_t *odd, int h);

/* 256 RGB entries (8 bits each, stride bytes apart), from the next frame */
void kv_set_palette(const uint8_t *rgb, int stride);

/* The second line of each doubled row darker, 0 (as the first) .. 10: at once */
void kv_set_scanlines(int level);

/* Between rows written to the PSRAM: waits, at most a line's time, until
 * core 1 has the split frame's next odd rows */
void kv_pace(void);

/* The picture off the PSRAM while the flash is written (they share the QSPI
 * bus): a frame there shows black meanwhile. Waits for core 1 to take it. */
void kv_hold_psram(bool hold);

/* A 320x240 SRAM frame (each pixel 2x2) and its 256 RGB entries shown
 * instead of the source from the next line on, until kv_show_overlay(NULL,
 * NULL, 0), which takes it off at the end of the frame, with a source set
 * meanwhile: it needs neither the PSRAM nor the flash (the progress screen
 * while the flash is written). */
void kv_show_overlay(const uint8_t *frame, const uint8_t *rgb, int stride);
bool kv_overlay_shown(void); /* or still to go at the next frame */

/* a PSRAM address's alias that bypasses the XIP cache */
uint8_t *kv_uncached(uint8_t *psram);

/* odd rows of a split frame shown not all read from PSRAM */
uint32_t kv_stream_late(void);
uint32_t kv_stream_missing(void); /* the words of them not read */

/* the source shown now (kv_set_source's arguments) */
void kv_get_source(const uint8_t **frame, int *w, int *h);

/* The pointer: composed over the lines as they are scanned out, so it moves
 * at every frame of the display whatever the game's take (14 a second in the
 * menus). Its picture: w x h palette indices, KEY see-through; false: too big
 * (the caller draws it). Its place, in the source's pixels, is taken at the
 * vsync. Off with every kv_set_source, until kv_cursor_show. */
#define KV_CURSOR_MAX 2304
uint8_t *kv_cursor_begin(int w, int h); /* the picture's memory (NULL: too big); then */
void kv_cursor_end(int w, int h, uint8_t key);
void kv_cursor_move(int x, int y);
void kv_cursor_show(bool on);

uint32_t kv_frame_count(void);
void kv_wait_vsync(void);

#ifdef __cplusplus
}
#endif
