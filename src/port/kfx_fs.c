/*
 * frank-dk1 — files on the microSD for KeeperFX: newlib's file syscalls on
 * FatFs (the engine keeps its stdio: fopen/fread/fseek in bflib_fileio.c),
 * the POSIX calls it adds (stat, access, mkdir, getcwd, opendir), and the
 * engine's own file search (LbFileFind*, which upstream has in linux.cpp).
 *
 * Paths are FatFs paths. The game's directory is the current one (FatFs
 * keeps it: f_chdir), so the engine's relative paths ("data/main.pal")
 * work as on a desktop; FatFs is case-insensitive, as DK's paths need.
 *
 * Read-only files larger than 64 KB get a fast-seek cluster map: the
 * engine seeks about its data files, and without one each seek back
 * walks the FAT chain. Core 0 only: FatFs is built without locks.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "kfx_progress.h"
#include "frank/input.h"
#include "pico/time.h"
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include "ff.h"
#include <dirent.h> /* src/compat/dirent.h: FatFs's own type is FFDIR */
#include "frank/platform.h"
#include "pico/stdio.h"

#define FIRST_FD 3
#define MAX_FILES 16
#define CLMT_WORDS 32 /* a contiguous file needs 4; a fragmented one gets a heap map */

typedef struct {
    FIL fil;
    DWORD clmt[CLMT_WORDS];
    DWORD *big_clmt;
    bool used;
} kfile_t;

/* bookkeeping only (FF_FS_TINY: the sectors go through the volume's window) */
static kfile_t files[MAX_FILES] __attribute__((section(".psram_bss")));

static kfile_t *file_of(int fd)
{
    int i = fd - FIRST_FD;
    return (i >= 0 && i < MAX_FILES && files[i].used) ? &files[i] : NULL;
}

static int fail(FRESULT fr)
{
    switch (fr) {
    case FR_NO_FILE:
    case FR_NO_PATH:
    case FR_INVALID_NAME: errno = ENOENT; break;
    case FR_DENIED:
    case FR_WRITE_PROTECTED: errno = EACCES; break;
    case FR_EXIST: errno = EEXIST; break;
    case FR_TOO_MANY_OPEN_FILES: errno = EMFILE; break;
    case FR_NOT_ENOUGH_CORE: errno = ENOMEM; break;
    default: errno = EIO; break;
    }
    return -1;
}

static void map_clusters(kfile_t *f)
{
    f->clmt[0] = CLMT_WORDS;
    f->fil.cltbl = f->clmt;
    FRESULT fr = f_lseek(&f->fil, CREATE_LINKMAP);
    if (fr == FR_NOT_ENOUGH_CORE) {
        DWORD need = f->clmt[0];
        f->big_clmt = malloc(need * sizeof(DWORD));
        if (f->big_clmt) {
            f->big_clmt[0] = need;
            f->fil.cltbl = f->big_clmt;
            fr = f_lseek(&f->fil, CREATE_LINKMAP);
        }
    }
    if (fr != FR_OK) {
        f->fil.cltbl = NULL;
        free(f->big_clmt);
        f->big_clmt = NULL;
    }
}

int _open(const char *name, int oflag, ...)
{
    int i = 0;
    while (i < MAX_FILES && files[i].used)
        i++;
    if (i == MAX_FILES) {
        errno = EMFILE;
        return -1;
    }
    BYTE mode;
    switch (oflag & O_ACCMODE) {
    case O_RDONLY: mode = FA_READ; break;
    case O_WRONLY: mode = FA_WRITE; break;
    default: mode = FA_READ | FA_WRITE; break;
    }
    if (oflag & O_CREAT)
        mode |= (oflag & O_EXCL) ? FA_CREATE_NEW : (oflag & O_TRUNC) ? FA_CREATE_ALWAYS : FA_OPEN_ALWAYS;
    else if (oflag & O_TRUNC)
        mode |= FA_CREATE_ALWAYS;
    if (oflag & O_APPEND)
        mode |= FA_OPEN_APPEND;

    kfile_t *f = &files[i];
    memset(f, 0, sizeof(*f));
    FRESULT fr = f_open(&f->fil, name, mode);
    if (fr != FR_OK)
        return fail(fr);
    f->used = true;
    if (mode == FA_READ && f_size(&f->fil) > 64 * 1024)
        map_clusters(f);
    return FIRST_FD + i;
}

int _close(int fd)
{
    kfile_t *f = file_of(fd);
    if (!f) {
        errno = EBADF;
        return -1;
    }
    FRESULT fr = f_close(&f->fil);
    free(f->big_clmt);
    f->big_clmt = NULL;
    f->used = false;
    return fr == FR_OK ? 0 : fail(fr);
}

/* The USB host served during long loads (each file read, 10 ms apart at
 * most): left 25 s without, its keyboard and mouse went silent. Never
 * re-entered (frank_input_poll is also the game loop's). */
static void input_keepalive(void)
{
    static uint32_t last;
    static bool busy;
    uint32_t now = time_us_32();
    if (busy || now - last < 10000)
        return;
    busy = true;
    last = now;
    frank_input_poll();
    busy = false;
}

int _read(int fd, char *buf, int len)
{
    frank_watchdog_feed(); /* a level load reads for seconds */
    kfx_progress_tick();   /* and the loading screen's bar moves with the time */
    input_keepalive();     /* and the USB host is served: a load blocks for 25 s */
    if (fd == 0)
        return 0;
    kfile_t *f = file_of(fd);
    if (!f) {
        errno = EBADF;
        return -1;
    }
    UINT got = 0;
    FRESULT fr = f_read(&f->fil, buf, (UINT)len, &got);
    return fr == FR_OK ? (int)got : fail(fr);
}

int _write(int fd, char *buf, int len)
{
    if (fd == 1 || fd == 2) {
        stdio_put_string(buf, len, false, true);
        return len;
    }
    kfile_t *f = file_of(fd);
    if (!f) {
        errno = EBADF;
        return -1;
    }
    UINT put = 0;
    FRESULT fr = f_write(&f->fil, buf, (UINT)len, &put);
    return fr == FR_OK ? (int)put : fail(fr);
}

off_t _lseek(int fd, off_t off, int whence)
{
    kfile_t *f = file_of(fd);
    if (!f) {
        errno = EBADF;
        return -1;
    }
    FSIZE_t pos;
    switch (whence) {
    case SEEK_SET: pos = (FSIZE_t)off; break;
    case SEEK_CUR: pos = f_tell(&f->fil) + off; break;
    case SEEK_END: pos = f_size(&f->fil) + off; break;
    default: errno = EINVAL; return -1;
    }
    /* a read-only file does not grow: FatFs would stop at the end anyway */
    if (!(f->fil.flag & FA_WRITE) && pos > f_size(&f->fil))
        pos = f_size(&f->fil);
    FRESULT fr = f_lseek(&f->fil, pos);
    return fr == FR_OK ? (off_t)f_tell(&f->fil) : fail(fr);
}

int _fstat(int fd, struct stat *st)
{
    memset(st, 0, sizeof(*st));
    if (fd < FIRST_FD) {
        st->st_mode = S_IFCHR;
        return 0;
    }
    kfile_t *f = file_of(fd);
    if (!f) {
        errno = EBADF;
        return -1;
    }
    st->st_mode = S_IFREG | 0644;
    st->st_size = (off_t)f_size(&f->fil);
    return 0;
}

int _isatty(int fd) { return fd < FIRST_FD; }

int _stat(const char *path, struct stat *st)
{
    memset(st, 0, sizeof(*st));
    FILINFO fi;
    FRESULT fr = f_stat(path, &fi);
    if (fr != FR_OK) {
        /* the root and "." have no directory entry */
        if (!strcmp(path, "/") || !strcmp(path, ".") || !strcmp(path, "./")) {
            st->st_mode = S_IFDIR | 0755;
            return 0;
        }
        return fail(fr);
    }
    st->st_mode = (fi.fattrib & AM_DIR) ? (S_IFDIR | 0755) : (S_IFREG | 0644);
    st->st_size = (off_t)fi.fsize;
    return 0;
}

int stat(const char *path, struct stat *st) { return _stat(path, st); }

int access(const char *path, int mode)
{
    struct stat st;
    if (_stat(path, &st) != 0)
        return -1;
    if ((mode & W_OK) && !S_ISDIR(st.st_mode)) {
        FILINFO fi;
        if (f_stat(path, &fi) == FR_OK && (fi.fattrib & AM_RDO)) {
            errno = EACCES;
            return -1;
        }
    }
    return 0;
}

int _unlink(const char *path)
{
    FRESULT fr = f_unlink(path);
    return fr == FR_OK ? 0 : fail(fr);
}

int unlink(const char *path) { return _unlink(path); }

int _rename(const char *from, const char *to)
{
    f_unlink(to); /* POSIX replaces the target; FatFs refuses */
    FRESULT fr = f_rename(from, to);
    return fr == FR_OK ? 0 : fail(fr);
}

int rename(const char *from, const char *to) { return _rename(from, to); }

int mkdir(const char *path, mode_t mode)
{
    (void)mode;
    /* these exist; FatFs says "invalid name", and the engine, which makes each
     * folder of "./save/fx1g0000.sav" from the first, then gave up: no game
     * was saved, nor its settings */
    if (!*path || !strcmp(path, ".") || !strcmp(path, "..")) {
        errno = EEXIST;
        return -1;
    }
    FRESULT fr = f_mkdir(path);
    return fr == FR_OK ? 0 : fail(fr);
}

char *getcwd(char *buf, size_t size)
{
    FRESULT fr = f_getcwd(buf, (UINT)size);
    if (fr != FR_OK) {
        fail(fr);
        return NULL;
    }
    return buf;
}

int chdir(const char *path)
{
    FRESULT fr = f_chdir(path);
    return fr == FR_OK ? 0 : fail(fr);
}

/* ---- <dirent.h> (src/compat/dirent.h) ---- */
struct kfx_dir {
    FFDIR dir;
    struct dirent ent;
};

DIR *opendir(const char *path)
{
    DIR *d = malloc(sizeof(*d));
    if (!d) {
        errno = ENOMEM;
        return NULL;
    }
    FRESULT fr = f_opendir(&d->dir, path);
    if (fr != FR_OK) {
        free(d);
        fail(fr);
        return NULL;
    }
    return d;
}

struct dirent *readdir(DIR *d)
{
    FILINFO fi;
    if (f_readdir(&d->dir, &fi) != FR_OK || fi.fname[0] == 0)
        return NULL;
    d->ent.d_type = (fi.fattrib & AM_DIR) ? DT_DIR : DT_REG;
    snprintf(d->ent.d_name, sizeof(d->ent.d_name), "%s", fi.fname);
    return &d->ent;
}

int closedir(DIR *d)
{
    f_closedir(&d->dir);
    free(d);
    return 0;
}

/* ---- the engine's file search (bflib_fileio.h): the regular files a
 * pattern matches, sorted by name without case, as upstream's linux.cpp ---- */
struct TbFileEntry {
    const char *Filename;
};

struct TbFileFind {
    char **names;
    int count, index;
};

static int name_cmp(const void *a, const void *b)
{
    return strcasecmp(*(char *const *)a, *(char *const *)b);
}

static void find_free(struct TbFileFind *ff)
{
    for (int i = 0; i < ff->count; i++)
        free(ff->names[i]);
    free(ff->names);
    free(ff);
}

struct TbFileFind *LbFileFindFirst(const char *filespec, struct TbFileEntry *fe)
{
    char dir[256];
    const char *slash = strrchr(filespec, '/');
    const char *pattern = slash ? slash + 1 : filespec;
    if (slash) {
        size_t n = (size_t)(slash - filespec);
        if (n >= sizeof(dir))
            return NULL;
        memcpy(dir, filespec, n);
        dir[n] = 0;
        if (n == 0)
            strcpy(dir, "/");
    } else {
        strcpy(dir, ".");
    }
    if (!*pattern)
        pattern = "*";

    struct TbFileFind *ff = calloc(1, sizeof(*ff));
    if (!ff)
        return NULL;
    FFDIR d;
    FILINFO fi;
    int cap = 0;
    for (FRESULT fr = f_findfirst(&d, &fi, dir, pattern); fr == FR_OK && fi.fname[0]; fr = f_findnext(&d, &fi)) {
        if (fi.fattrib & AM_DIR)
            continue;
        if (ff->count == cap) {
            cap = cap ? cap * 2 : 16;
            char **n = realloc(ff->names, (size_t)cap * sizeof(char *));
            if (!n)
                break;
            ff->names = n;
        }
        ff->names[ff->count] = strdup(fi.fname);
        if (ff->names[ff->count])
            ff->count++;
    }
    f_closedir(&d);
    if (!ff->count) {
        find_free(ff);
        return NULL;
    }
    qsort(ff->names, (size_t)ff->count, sizeof(char *), name_cmp);
    fe->Filename = ff->names[0];
    return ff;
}

int LbFileFindNext(struct TbFileFind *ff, struct TbFileEntry *fe)
{
    if (!ff || ++ff->index >= ff->count)
        return -1;
    fe->Filename = ff->names[ff->index];
    return 1;
}

void LbFileFindEnd(struct TbFileFind *ff)
{
    if (ff)
        find_free(ff);
}
