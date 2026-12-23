/*
 * frank-dk1 — included first in every engine source (-include): what the
 * board's newlib lacks that KeeperFX takes from a desktop libc.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef FRANK_DK1_KFX_BOARD_H
#define FRANK_DK1_KFX_BOARD_H
#include <strings.h>
/* a function of a source in SRAM (CMakeLists.txt, KFX_SRAM_CODE) that is
 * seldom used: left in the flash */
#define KFX_IN_FLASH __attribute__((noinline, section(".flashdata.kfx_text")))
/* data the engine reads all the time: in SRAM (its .bss is in the PSRAM) */
#define KFX_IN_SRAM(name) __attribute__((section(".sram_bss." name)))
#ifndef stricmp
#define stricmp strcasecmp
#endif
#ifndef strnicmp
#define strnicmp strncasecmp
#endif
#endif
