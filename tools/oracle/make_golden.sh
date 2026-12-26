#!/bin/sh
# Regenerate golden files: make_golden.sh OUT_DIR [PATTERN]
# PATTERN is a grep filter over jobs (SEED:DECK:STAKE:VARIANT). LUAJIT and JOBS (default 6) override.
here=$(dirname "$0")
out=${1:?usage: make_golden.sh OUT_DIR [PATTERN]}
LUAJIT=${LUAJIT:-/s/work/psp-balatro-parity/luajit-src/src/luajit.exe}
mkdir -p "$out"

red="ABCD1234 TUTORIAL 7LB2WVPK 11111111 ZZZZZZZZ TESTSEED 5N6DLPZW 1A2B3C4D PSPARITY JKER2345
K9QF7M3X 8H4TNWLC UV6E2YRB G3ZJ5PDS 4CXM8KAF WQ7R1NHT 2BVL9EGY T5SD6FUJ M8PZ3KCQ XN4W7HBA
9YRG2TLE D6FJ5VSU C1KQ8MZP HB3X4NWA LE7Y9RGT US2D6JFV PZ5M1CQK A8WN7BHX RT4G3YEL FV9J2SUD"
others="ABCD1234 7LB2WVPK K9QF7M3X 8H4TNWLC UV6E2YRB G3ZJ5PDS"
decks="b_blue b_yellow b_green b_black b_magic b_nebula b_ghost b_abandoned b_checkered b_zodiac b_painted b_anaglyph b_plasma b_erratic"

for v in base skip; do
  for s in $red; do echo "$s:b_red:1:$v"; done
  for d in $decks; do for s in $others; do echo "$s:$d:1:$v"; done; done
  for k in 2 3 4 5 6 7 8; do for s in ABCD1234 7LB2WVPK K9QF7M3X; do echo "$s:b_red:$k:$v"; done; done
done | grep -e "${2:-.}" | xargs -P "${JOBS:-6}" -n 1 "$LUAJIT" "$here/scenario.lua" "$out"
