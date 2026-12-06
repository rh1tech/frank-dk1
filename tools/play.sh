#!/bin/bash
# frank-dk1 — tools/play.py with frank-sdk's venv python (pyserial, the bench capture)
#   tools/play.sh tools/scripts/level1.txt
# SPDX-License-Identifier: GPL-2.0-or-later
cd "$(dirname "$0")/.."
exec "$(dirname "$PWD")/frank-sdk/mcp/.venv/bin/python" tools/play.py "$@"
