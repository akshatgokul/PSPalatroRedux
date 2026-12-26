#!/bin/sh
# Regenerate the in-round golden files: make_rolls.sh [OUT_DIR [PATTERN]]
# One process per site. PATTERN is a grep filter over site ids. LUAJIT and JOBS (default 9) override.
here=$(dirname "$0")
out=${1:-$here/../../tests/parity/golden_rolls}
LUAJIT=${LUAJIT:-/s/work/psp-balatro-parity/luajit-src/src/luajit.exe}
mkdir -p "$out"
"$LUAJIT" "$here/rolls.lua" --list | tr -d '\r' | grep -e "${2:-.}" | xargs -P "${JOBS:-9}" -n 1 "$LUAJIT" "$here/rolls.lua" "$out"
