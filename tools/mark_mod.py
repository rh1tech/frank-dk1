#!/usr/bin/env python3
"""
frank-dk1 — put the modification banner on the first line of changed
KeeperFX files (GPL-2.0 section 2a: a changed file says so).

  tools/mark_mod.py keeperfx/src/FILE...

Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
SPDX-License-Identifier: GPL-2.0-or-later
"""
import sys

BANNER = 'Modified for frank-dk1 (RP2350 port), 2026. Changes are marked "frank-dk1:".'

for path in sys.argv[1:]:
    text = open(path, encoding="utf-8", errors="surrogateescape").read()
    if BANNER in text.split("\n", 1)[0]:
        continue
    open(path, "w", encoding="utf-8", errors="surrogateescape").write(f"// {BANNER}\n" + text)
    print("marked", path)
