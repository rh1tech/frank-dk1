#!/usr/bin/env python3
"""
frank-dk1 — a "prof" dump (frank-sdk's sampling profiler: core 0's PC, eight to a
line between PROF BEGIN and PROF END) as a table of functions, from the ELF's symbols.

  tools/prof.py LOG [build-m2/m2_frank-dk1.elf] [TOP]

Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
SPDX-License-Identifier: GPL-2.0-or-later
"""
import bisect
import re
import subprocess
import sys

log = sys.argv[1]
elf = sys.argv[2] if len(sys.argv) > 2 else "build-m2/m2_frank-dk1.elf"
top = int(sys.argv[3]) if len(sys.argv) > 3 else 30
pairs = "--pairs" in sys.argv  # samples are PC, LR pairs ("~C profpairs~")

syms = []
out = subprocess.run(["arm-none-eabi-nm", "-n", "-S", "--defined-only", elf], capture_output=True, text=True).stdout
for line in out.splitlines():
    p = line.split()
    if len(p) == 4 and p[2] in "tTwW":
        syms.append((int(p[0], 16), int(p[1], 16), p[3]))
syms.sort()
starts = [s[0] for s in syms]


def name_of(a):
    i = bisect.bisect_right(starts, a) - 1
    if i >= 0 and syms[i][0] <= a < syms[i][0] + max(syms[i][1], 2):
        return syms[i][2]
    return "?%08x" % a


counts = {}
total = 0
inside = False
for line in open(log, errors="ignore"):
    if line.startswith("PROF BEGIN"):
        inside = True
        continue
    if line.startswith("PROF END"):
        inside = False
        continue
    if inside:
        words = [int(w, 16) for w in line.split() if re.fullmatch(r"[0-9a-fA-F]{8}", w)]
        step = 2 if pairs else 1
        for i in range(0, len(words) - step + 1, step):
            name = name_of(words[i])
            if pairs:
                name += "  <- " + name_of(words[i + 1] & ~1)
            counts[name] = counts.get(name, 0) + 1
            total += 1
print("%d samples" % total)
for name, n in sorted(counts.items(), key=lambda x: -x[1])[:top]:
    print("%6.1f%%  %6d  %s" % (100.0 * n / max(total, 1), n, name))
