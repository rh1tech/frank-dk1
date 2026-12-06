#!/usr/bin/env python3
"""
frank-dk1 — the sizes of the engine's structs on the board (arm-none-eabi,
the engine's flags): every member of struct Game, and the main structs.

  tools/sizes.py [STRUCT]     (default: Game)

Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
SPDX-License-Identifier: GPL-2.0-or-later
"""
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
from engine_sources import INCLUDES, DEFINES, FORCE_INCLUDE  # noqa: E402

HEADERS = ["pre_inc.h", "globals.h", "game_legacy.h", "thing_data.h", "creature_control.h",
           "map_data.h", "map_columns.h", "dungeon_data.h", "player_data.h", "room_data.h"]
MAIN = ["Game", "Thing", "CreatureControl", "Map", "Column", "Dungeon", "PlayerInfo", "Room",
        "Computer2", "SlabMap"]


def members(struct):
    """The member names of struct (top level, by a rough parse of the header)."""
    for h in os.listdir(os.path.join(ROOT, "keeperfx/src")):
        if not h.endswith(".h"):
            continue
        text = open(os.path.join(ROOT, "keeperfx/src", h), errors="ignore").read()
        m = re.search(r"^struct %s \{(.*?)^\};" % struct, text, re.S | re.M)
        if not m:
            continue
        body, depth, out = m.group(1), 0, []
        for line in body.splitlines():
            code = line.split("//")[0]
            if depth == 0:
                mm = re.search(r"([A-Za-z_]\w*)\s*(\[[^;]*\])?\s*;\s*$", code.strip())
                if mm and "(" not in code:
                    out.append(mm.group(1))
            depth += code.count("{") - code.count("}")
        return out
    return []


def main():
    struct = sys.argv[1] if len(sys.argv) > 1 else "Game"
    names = members(struct)
    with tempfile.TemporaryDirectory() as d:
        src = os.path.join(d, "s.c")
        with open(src, "w") as f:
            for h in HEADERS:
                f.write(f'#include "{h}"\n')
            for s in MAIN:
                f.write(f"char main_{s}[sizeof(struct {s})];\n")
            for n in names:
                f.write(f"char m_{n}[sizeof(((struct {struct} *)0)->{n})];\n")
        obj = os.path.join(d, "s.o")
        cmd = ["arm-none-eabi-gcc", "-mcpu=cortex-m33", "-mthumb", "-std=gnu11", "-w", "-c",
               "-fsigned-char", "-fno-short-enums", "-include", os.path.join(ROOT, FORCE_INCLUDE)]
        cmd += ["-I" + os.path.join(ROOT, i) for i in INCLUDES] + ["-D" + x for x in DEFINES]
        p = subprocess.run(cmd + [src, "-o", obj], capture_output=True, text=True)
        if p.returncode:
            print(p.stderr[:3000])
            return 1
        nm = subprocess.run(["arm-none-eabi-nm", "-S", obj], capture_output=True, text=True).stdout
    sizes = {}
    for l in nm.splitlines():
        p = l.split()
        if len(p) == 4:
            sizes[p[3]] = int(p[1], 16)
    for s in MAIN:
        print(f"{sizes.get('main_' + s, 0):10d}  struct {s}")
    print()
    for n, sz in sorted(((n, sizes.get("m_" + n, 0)) for n in names), key=lambda x: -x[1])[:40]:
        print(f"{sz:10d}  {struct}.{n}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
