#!/bin/bash
# frank-dk1 — release images for every board: ./release.sh [A.BB]
# Output: release/<board>_frank-dk1_A_BB.uf2 (console on the UART: the native USB is the host)
# SPDX-License-Identifier: GPL-2.0-or-later
set -e
cd "$(dirname "$0")"
[ -n "$1" ] && echo "$1" > version.txt
V=$(tr -d '[:space:]' < version.txt); V=${V//./_}
mkdir -p release
for b in M2 NA NB OL TW FN; do
    ./build.sh "$b" -clean -uart >/dev/null
    l=$(echo "$b" | tr A-Z a-z)
    cp "build-$l/${l}_frank-dk1.uf2" "release/${l}_frank-dk1_$V.uf2"
    echo "release/${l}_frank-dk1_$V.uf2"
done
