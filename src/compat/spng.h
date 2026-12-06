/*
 * frank-dk1 — the PNG decoder's interface as custom_sprites.c calls it. The
 * board loads no PNG sprites yet (src/port/kfx_stubs.c: every context fails
 * to open), so mods' extra sprites are skipped and the game's own are used.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef FRANK_DK1_SPNG_H
#define FRANK_DK1_SPNG_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct spng_ctx spng_ctx;
enum { SPNG_FMT_RGBA8 = 1, SPNG_FMT_PNG = 256 };
enum { SPNG_DECODE_TRNS = 1 };
enum { SPNG_CRC_USE = 2 };
struct spng_ihdr {
    uint32_t width, height;
    uint8_t bit_depth, color_type, compression_method, filter_method, interlace_method;
};
struct spng_plte_entry { uint8_t red, green, blue, alpha; };
struct spng_plte { uint32_t n_entries; struct spng_plte_entry entries[256]; };
struct spng_text {
    char keyword[80];
    int type;
    size_t length;
    char *text;
    uint8_t compression_flag, compression_method;
    char *language_tag, *translated_keyword;
};
typedef int spng_rw_fn(spng_ctx *ctx, void *user, void *data, size_t n);
spng_ctx *spng_ctx_new(int flags);
void spng_ctx_free(spng_ctx *ctx);
int spng_set_png_buffer(spng_ctx *ctx, const void *buf, size_t size);
int spng_set_png_stream(spng_ctx *ctx, spng_rw_fn *fn, void *user);
int spng_set_crc_action(spng_ctx *ctx, int critical, int ancillary);
int spng_set_chunk_limits(spng_ctx *ctx, size_t chunk_size, size_t cache_size);
int spng_get_ihdr(spng_ctx *ctx, struct spng_ihdr *ihdr);
int spng_get_plte(spng_ctx *ctx, struct spng_plte *plte);
int spng_get_text(spng_ctx *ctx, struct spng_text *text, uint32_t *n_text);
int spng_decoded_image_size(spng_ctx *ctx, int fmt, size_t *len);
int spng_decode_image(spng_ctx *ctx, void *out, size_t len, int fmt, int flags);
const char *spng_strerror(int err);
#ifdef __cplusplus
}
#endif
#endif
