#!/bin/bash
# frank-dk1 — build for one board: ./build.sh [BOARD] [-clean] [-uart] [-hid]
#   BOARD: M2 NA NB OL FN FZ (default M2), or HOST (SDL2 on this machine); -uart: console on the UART;
#   -hid: the native USB port hosts a keyboard and mouse (no console; build-<board>-hid)
# Output: build-<board>[-hid]/<board>_frank-dk1.uf2
# SPDX-License-Identifier: GPL-2.0-or-later
set -e
cd "$(dirname "$0")"
BOARD=M2; CLEAN=0; CONSOLE=""; SUFFIX=""
for a in "$@"; do
    case $a in
        -clean) CLEAN=1 ;;
        -uart) CONSOLE="-DFRANK_CONSOLE=uart" ;;
        -usb) CONSOLE="-DFRANK_CONSOLE=usb" ;;
        -hid) CONSOLE="-DFRANK_CONSOLE=none -DFRANK_USB_HOST=native"; SUFFIX="-hid" ;;
        -D*) CONSOLE="$CONSOLE $a" ;;   # a cmake option (-DDK1_MHZ=252)
        -h|--help) sed -n 2,5p "$0"; exit 0 ;;
        *) BOARD=$(echo "$a" | tr a-z A-Z) ;;
    esac
done
if [ "$BOARD" = HOST ]; then   # the firmware on SDL2, on this machine (frank-sdk/host)
    B=build-host; [ $CLEAN = 1 ] && rm -rf "$B"
    cmake -S "${FRANK_SDK:-frank-sdk}/host" -B "$B" -DAPP_DIR="$PWD" && cmake --build "$B"
    echo "$B/frank_app [-sd DIR]"; exit 0
fi
B=build-$(echo "$BOARD" | tr A-Z a-z)$SUFFIX
[ $CLEAN = 1 ] && rm -rf "$B"
: "${PICO_SDK_PATH:=$HOME/pico/pico-sdk}"
cmake -S . -B "$B" -G Ninja -DFRANK_BOARD="$BOARD" -DPICO_SDK_PATH="$PICO_SDK_PATH" $CONSOLE ${FRANK_SDK:+-DFRANK_SDK=$FRANK_SDK}
cmake --build "$B"
ls -1 "$B"/*.uf2
