/*
 * frank-dk1 — a big TOML config parsed a few sections at a time.
 *
 * KeeperFX's TOML reader builds the whole file as a tree of values: the
 * slab and column sets (156 and 178 KB of text) take 3.5 MB each that way,
 * more than the board's heap. Their loaders only act on the sections that
 * are there (config_slabsets.c, config_effects.c), so the file is read
 * through a window of WINDOW bytes, cut into chunks of whole section groups
 * (a top-level name and its sub-tables: [slab5], [slab5.S],
 * [[slab5.ALL_objects]]) of about CHUNK bytes, and each chunk is parsed and
 * loaded on its own.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "pre_inc.h"
#include "globals.h"
#include "bflib_basics.h"
#include "bflib_fileio.h"
#include "config.h"
#include "kfx_toml.h"
#include "post_inc.h"

#define CHUNK 8192
#define WINDOW (3 * CHUNK)

/* the top-level name of a section header line ("[slab5.S]" -> "slab5"), or
 * 0 when the line is not one */
static size_t group_of(const char *line, const char *end, const char **name)
{
    while (line < end && (*line == ' ' || *line == '\t'))
        line++;
    if (line >= end || *line != '[')
        return 0;
    while (line < end && *line == '[')
        line++;
    *name = line;
    size_t n = 0;
    while (line + n < end && line[n] != '.' && line[n] != ']' && line[n] != '\n')
        n++;
    return n;
}

static void refill(struct KfxTomlChunks *c)
{
    if (c->pos) {
        memmove(c->buf, c->buf + c->pos, c->len - c->pos);
        c->len -= c->pos;
        c->pos = 0;
    }
    if (!c->eof && c->len < WINDOW) {
        long got = LbFileRead(c->file, c->buf + c->len, WINDOW - c->len);
        if (got <= 0)
            c->eof = true;
        else
            c->len += (size_t)got;
    }
}

TbBool kfx_toml_open(struct KfxTomlChunks *c, const char *fname, unsigned short flags)
{
    memset(c, 0, sizeof(*c));
    if (LbFileLength(fname) < MIN_CONFIG_FILE_SIZE) {
        if (!(flags & CnfLd_IgnoreErrors))
            WARNMSG("file \"%s\" doesn't exist or is too small.", fname);
        return false;
    }
    c->file = LbFileOpen(fname, Lb_FILE_MODE_READ_ONLY);
    if (!c->file)
        return false;
    c->buf = (char *)malloc(WINDOW + 1);
    if (!c->buf) {
        LbFileClose(c->file);
        return false;
    }
    c->fname = fname;
    return true;
}

TbBool kfx_toml_next(struct KfxTomlChunks *c, VALUE *root)
{
    if (!c->buf)
        return false;
    refill(c);
    if (c->len == 0)
        return false;
    char *start = c->buf, *end = c->buf + c->len;
    char *p = start, *cut = NULL, *last_group = NULL;
    const char *group = NULL;
    size_t group_len = 0;
    while (p < end) {
        char *eol = memchr(p, '\n', (size_t)(end - p));
        if (!eol && !c->eof)
            break; /* a line not yet read whole */
        char *next = eol ? eol + 1 : end;
        const char *name;
        size_t n = group_of(p, next, &name);
        if (n) {
            if (group && (n != group_len || memcmp(name, group, n) != 0)) {
                last_group = p;
                if ((size_t)(p - start) >= CHUNK) {
                    cut = p; /* a new group, and this chunk is big enough */
                    break;
                }
            }
            group = name;
            group_len = n;
        }
        p = next;
    }
    if (!cut)
        cut = (c->eof && p >= end) ? end : (last_group ? last_group : end);
    char keep = *cut;
    *cut = '\0';
    char err[255];
    int rc = toml_parse(start, err, sizeof(err), root);
    *cut = keep;
    c->pos = (size_t)(cut - c->buf);
    if (rc) {
        WARNMSG("Unable to load %s file\n %s", c->fname, err);
        c->len = 0;
        c->eof = true;
        return false;
    }
    return true;
}

void kfx_toml_close(struct KfxTomlChunks *c)
{
    free(c->buf);
    c->buf = NULL;
    if (c->file)
        LbFileClose(c->file);
    c->file = NULL;
}
