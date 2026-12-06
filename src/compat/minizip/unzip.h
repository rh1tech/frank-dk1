/*
 * frank-dk1 — minizip's reader as custom_sprites.c calls it. The board opens
 * no zip packs yet (src/port/kfx_stubs.c: unzOpen fails), so a mod's packed
 * sprites are skipped.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef FRANK_DK1_UNZIP_H
#define FRANK_DK1_UNZIP_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef void *unzFile;
#define UNZ_OK 0
#define UNZ_END_OF_LIST_OF_FILE (-100)
typedef struct unz_file_info64 {
    uint64_t compressed_size, uncompressed_size;
    unsigned long size_filename, size_file_extra, size_file_comment;
    unsigned long crc, compression_method;
} unz_file_info64;
typedef struct unz64_file_pos { uint64_t pos_in_zip_directory, num_of_file; } unz64_file_pos;
unzFile unzOpen(const char *path);
int unzClose(unzFile f);
int unzGoToFirstFile(unzFile f);
int unzGoToNextFile(unzFile f);
int unzLocateFile(unzFile f, const char *name, int case_sensitivity);
int unzGetCurrentFileInfo64(unzFile f, unz_file_info64 *info, char *name, unsigned long name_size,
                            void *extra, unsigned long extra_size, char *comment, unsigned long comment_size);
int unzGetFilePos64(unzFile f, unz64_file_pos *pos);
int unzGoToFilePos64(unzFile f, const unz64_file_pos *pos);
int unzOpenCurrentFile(unzFile f);
int unzReadCurrentFile(unzFile f, void *buf, unsigned len);
int unzCloseCurrentFile(unzFile f);
#ifdef __cplusplus
}
#endif
#endif
