#!/bin/bash
# frank-dk1 — release images for every board: ./release.sh [A.BB]
# Output: release/<board>_frank-dk1_504_A_BB.uf2, each board at 504 MHz only:
# the game is not playable at 252 MHz, so no 252 (or 378) MHz image is released. The native USB hosts the keyboard and mouse, the
# console on the UART; FN and FZ: the keyboard and mouse on PIO-USB, the console on
# the native USB
# SPDX-License-Identifier: GPL-2.0-or-later
set -e
cd "$(dirname "$0")"
[ -n "$1" ] && echo "$1" > version.txt
V=$(tr -d '[:space:]' < version.txt); V=${V//./_}
mkdir -p release
for mhz in 504; do
for b in M2 NA NB OL FN FZ; do
    if [ "$b" = FN ] || [ "$b" = FZ ]; then m=""; else m=-uart; fi
    ./build.sh "$b" -clean $m -DDK1_MHZ=$mhz >/dev/null
    l=$(echo "$b" | tr A-Z a-z)
    cp "build-$l/${l}_frank-dk1.uf2" "release/${l}_frank-dk1_${mhz}_$V.uf2"
    echo "release/${l}_frank-dk1_${mhz}_$V.uf2"
done
done
