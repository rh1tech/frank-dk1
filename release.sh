#!/bin/bash
# frank-dk1 — release images for every board: ./release.sh [A.BB]
# Output: release/<board>_frank-dk1_A_BB.uf2. The clocks are settings (F12):
# an image starts at the safe ones and goes to 504 MHz. The native USB hosts
# the keyboard and mouse, the console on the UART; FN and FZ: the keyboard and
# mouse on PIO-USB, the console on the native USB; Z0: on both ports, no console
# SPDX-License-Identifier: GPL-2.0-or-later
set -e
cd "$(dirname "$0")"
[ -n "$1" ] && echo "$1" > version.txt
V=$(tr -d '[:space:]' < version.txt); V=${V//./_}
mkdir -p release
for b in M2 NA NB OL FN FZ Z0; do
    if [ "$b" = FN ] || [ "$b" = FZ ] || [ "$b" = Z0 ]; then m=""; else m=-uart; fi
    ./build.sh "$b" -clean $m >/dev/null
    l=$(echo "$b" | tr A-Z a-z)
    cp "build-$l/${l}_frank-dk1.uf2" "release/${l}_frank-dk1_$V.uf2"
    echo "release/${l}_frank-dk1_$V.uf2"
done
