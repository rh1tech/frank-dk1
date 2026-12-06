/*
 * frank-dk1 — a big TOML config parsed a few sections at a time (kfx_toml.c).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once
#include "bflib_basics.h"
#include "bflib_fileio.h"
#include <toml.h>

#ifdef __cplusplus
extern "C" {
#endif

struct KfxTomlChunks {
    char *buf;          /* the window */
    size_t len, pos;    /* bytes in it, the next chunk's start */
    TbFileHandle file;
    TbBool eof;
    const char *fname;
};

/* the file's text read (flags as load_toml_file's) */
TbBool kfx_toml_open(struct KfxTomlChunks *c, const char *fname, unsigned short flags);
/* the next chunk of whole section groups parsed into root (value_fini it
 * after use); false at the end or on a parse error */
TbBool kfx_toml_next(struct KfxTomlChunks *c, VALUE *root);
void kfx_toml_close(struct KfxTomlChunks *c);

#ifdef __cplusplus
}
#endif
