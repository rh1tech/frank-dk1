/*
 * frank-dk1 — directory listing on the microSD (FatFs), for bflib_fileio.c
 * (src/port/kfx_fs.c). newlib's <dirent.h> is an #error on this target.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef FRANK_DK1_DIRENT_H
#define FRANK_DK1_DIRENT_H
#ifdef __cplusplus
extern "C" {
#endif
#define DT_UNKNOWN 0
#define DT_DIR 4
#define DT_REG 8
struct dirent {
    unsigned char d_type;
    char d_name[256];
};
typedef struct kfx_dir DIR;
DIR *opendir(const char *path);
struct dirent *readdir(DIR *dir);
int closedir(DIR *dir);
#ifdef __cplusplus
}
#endif
#endif
