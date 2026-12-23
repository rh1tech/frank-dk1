#!/bin/sh
# frank-dk1 — the two-core triangle drawing against the engine's own
# Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
# SPDX-License-Identifier: GPL-2.0-or-later
set -e
cd "$(dirname "$0")"
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
sed -e '/^#include/d' -e 's/unsigned long/unsigned int/g' -e 's/\([^a-z_]\)long\([^a-z_]\)/\1int\2/g' -e 's/^long /int /' \
    ../keeperfx/src/bflib_render_gpoly.c > "$D/gpoly_engine.inc"
cc -O2 -w -fwrapv -I"$D" -o "$D/t" gpoly_test.c
"$D/t" "$@"
