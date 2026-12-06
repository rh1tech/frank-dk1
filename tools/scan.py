#!/usr/bin/env python3
"""
frank-dk1 — compile every engine source for the board's CPU and group the
errors, without a full build: what still needs porting.

  tools/scan.py [-j N] [-v] [FILE...]

Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
SPDX-License-Identifier: GPL-2.0-or-later
"""
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
from engine_sources import engine_sources, INCLUDES, DEFINES, CXX_EXCEPTIONS, FORCE_INCLUDE  # noqa: E402

CC = "arm-none-eabi-gcc"
CXX = "arm-none-eabi-g++"
CPU = ["-mcpu=cortex-m33", "-mthumb", "-mfloat-abi=softfp", "-mfpu=fpv5-sp-d16"]


def compile_one(src):
    cxx = src.endswith(".cpp")
    cmd = [CXX if cxx else CC] + CPU + ["-fsyntax-only", "-fsigned-char", "-w"]
    if cxx:
        cmd += ["-std=gnu++20", "-fno-rtti"]
        cmd += [] if src in CXX_EXCEPTIONS else ["-fno-exceptions"]
    else:
        cmd += ["-std=gnu11"]
    cmd += ["-include", os.path.join(ROOT, FORCE_INCLUDE)]
    cmd += ["-I" + os.path.join(ROOT, i) for i in INCLUDES]
    cmd += ["-D" + d for d in DEFINES]
    cmd.append(os.path.join(ROOT, src))
    p = subprocess.run(cmd, capture_output=True, text=True)
    errs = [l for l in p.stderr.splitlines() if "error" in l]
    return src, errs


def main():
    args = sys.argv[1:]
    verbose = "-v" in args
    args = [a for a in args if a != "-v"]
    files = args or engine_sources()
    with ThreadPoolExecutor(os.cpu_count()) as ex:
        results = list(ex.map(compile_one, files))
    bad = [(s, e) for s, e in results if e]
    for s, errs in bad:
        print(f"{s}: {len(errs)} errors")
        for e in errs[: (50 if verbose else 3)]:
            print("   ", e.replace(ROOT + "/", "")[:220])
    print(f"\n{len(files) - len(bad)}/{len(files)} compile")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
