/*
 * frank-dk1 — read-only game files mirrored in the flash and read in place
 * (XIP): the creature sprites (creature.jty, megabytes, drawn straight from
 * there) and other big files the engine only reads. The first use copies a
 * file from the microSD; a changed file (size or date) is copied again.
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

/* The bytes of the file at path (a FatFs path, relative to the game's
 * directory), in flash; NULL when it is not there and cannot be put there
 * (no such file, no room: the caller reads it as usual). */
const uint8_t *kfx_flash_map(const char *path, uint32_t *size);

/* A file made on the board from source (a conversion), "name": its bytes
 * in flash if made from this very source (size, date), else NULL. */
const uint8_t *kfx_flash_find(const char *name, const char *source, uint32_t *size);
/* Making one: room for max_size bytes, then the bytes in order, then the
 * end (its pointer and size; NULL on failure). */
bool kfx_flash_begin(const char *name, const char *source, uint32_t max_size);
bool kfx_flash_put(const void *data, uint32_t n);
uint32_t kfx_flash_tell(void);
const uint8_t *kfx_flash_end(uint32_t *size);

/* Forget every mirrored file (the next maps copy them again). */
void kfx_flash_wipe(void);

/* Each mirror compared with its file on the card. */
void kfx_flash_verify(void);

/* The mirrors on the console. */
void kfx_flash_report(void);

#ifdef __cplusplus
}
#endif
