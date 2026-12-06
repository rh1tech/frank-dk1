#!/bin/bash
# frank-dk1 — build quietly: the errors, the undefined symbols and the memory use only
#   tools/b.sh [BOARD] [-clean]
# SPDX-License-Identifier: GPL-2.0-or-later
cd "$(dirname "$0")/.."
LOG=build-$(echo "${1:-M2}" | tr A-Z a-z).log
./build.sh "$@" > "$LOG" 2>&1
rc=$?
grep -E "error:|FAILED:" "$LOG" | grep -v "^/opt\|^/Applications" | cut -c1-240 | head -30
grep -oE "undefined reference to \`[^']+'" "$LOG" | sort -u | head -60
grep -E "^ +(FLASH|RAM|PSRAM|SCRATCH_X|SCRATCH_Y|STACK_RAM):" "$LOG"
ls -1 build-*/*.uf2 2>/dev/null | head -3
exit $rc
