#!/usr/bin/env bash
# Replay the oracle's golden files through src/core/balapool.c. Run from the repo root:
#   tests/parity/pools/run.sh [golden dir or .jsonl files]
set -eu
if [ $# -eq 0 ]; then
    base=tests/parity/golden
    [ -d "$base" ] || base=../oracle/tests/parity/golden    # the oracle's worktree, before it is merged
    set -- "$base" tests/parity/pools/golden
fi
files=()
for arg in "$@"; do
    if [ -d "$arg" ]; then
        for f in "$arg"/*_b_*.jsonl; do [ -e "$f" ] && files+=("$f"); done
    else
        files+=("$arg")
    fi
done
[ ${#files[@]} -gt 0 ] || { echo "no golden files in: $*" >&2; exit 2; }

out=$(mktemp -d); out=$(cygpath -m "$out" 2>/dev/null || echo "$out")
trap 'rm -rf "$out"' EXIT
for test in limits replay; do
    gcc -std=gnu99 -O2 -msse2 -mfpmath=sse -ffp-contract=off -Wall -Wextra -Werror -Isrc \
        tests/parity/pools/$test.c src/core/balapool.c src/core/pool_data.c src/core/ljrng.c -lm -o "$out/$test"
done
"$out/limits"
"$out/replay" "$out/trace.tmp" "${files[@]}"
