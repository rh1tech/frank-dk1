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
#ifndef stricmp
#define stricmp strcasecmp
#endif
#ifndef strnicmp
#define strnicmp strncasecmp
#endif
#endif
