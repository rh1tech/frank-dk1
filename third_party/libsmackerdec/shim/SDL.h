/*
 * frank-dk1 — the part of SDL's file interface libsmackerdec reads Smacker
 * files through (SDL_RWops), on the C library's files (the card, through
 * src/port/kfx_fs.c). Only libsmackerdec's sources see this header.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef int64_t Sint64;
typedef int32_t Sint32;
typedef uint32_t Uint32;
typedef uint16_t Uint16;
typedef uint8_t Uint8;

#define RW_SEEK_SET SEEK_SET
#define RW_SEEK_CUR SEEK_CUR
#define RW_SEEK_END SEEK_END

typedef struct SDL_RWops {
    FILE *f;
} SDL_RWops;

static inline SDL_RWops *SDL_RWFromFile(const char *path, const char *mode)
{
    FILE *f = fopen(path, mode);
    if (!f)
        return NULL;
    SDL_RWops *rw = (SDL_RWops *)malloc(sizeof(SDL_RWops));
    if (!rw) {
        fclose(f);
        return NULL;
    }
    rw->f = f;
    return rw;
}

static inline size_t SDL_RWread(SDL_RWops *rw, void *ptr, size_t size, size_t n) { return fread(ptr, size, n, rw->f); }

static inline Sint64 SDL_RWseek(SDL_RWops *rw, Sint64 offset, int whence)
{
    if (fseek(rw->f, (long)offset, whence) != 0)
        return -1;
    return ftell(rw->f);
}

static inline Sint64 SDL_RWtell(SDL_RWops *rw) { return ftell(rw->f); }

static inline int SDL_RWclose(SDL_RWops *rw)
{
    int r = fclose(rw->f);
    free(rw);
    return r;
}

/* the board is little-endian */
#define SDL_SwapLE32(x) (x)
#define SDL_SwapLE16(x) (x)
#define SDL_SwapBE32(x) __builtin_bswap32(x)
#define SDL_SwapBE16(x) __builtin_bswap16(x)
