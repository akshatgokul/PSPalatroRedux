#!/usr/bin/env bash
# Replay the oracle's in-round golden files through the port's real code. Run from the repo root:
#   tests/parity/rolls/run.sh [golden dir or .jsonl files]
set -eu
[ $# -gt 0 ] || set -- tests/parity/golden_rolls
files=()
for arg in "$@"; do
    if [ -d "$arg" ]; then
        for f in "$arg"/*.jsonl; do [ -e "$f" ] && files+=("$f"); done
    else
        files+=("$arg")
    fi
done
[ ${#files[@]} -gt 0 ] || { echo "no golden files in: $*" >&2; exit 2; }

out=$(mktemp -d); out=$(cygpath -m "$out" 2>/dev/null || echo "$out")
trap 'rm -rf "$out"' EXIT
export out
compile() {
    gcc -std=gnu99 -O2 -w -msse2 -mfpmath=sse -ffp-contract=off -Itests/psp_stub -Isrc -c "$1" -o "$out/$(basename "$1" .c).o"
}
export -f compile
jobs=$(( $(nproc 2>/dev/null || echo 2) / 2 )); [ "$jobs" -gt 0 ] || jobs=1
engine=(src/core/*.c src/game.c src/game_util.c src/automated_events.c src/entity_event.c src/ini.c tests/host_stubs.c)
printf '%s\n' "${engine[@]}" tests/parity/rolls/{replay,pools}.c | xargs -P "$jobs" -I{} bash -c 'compile {}'
objects=(); for f in "${engine[@]}"; do objects+=("$out/$(basename "$f" .c).o"); done
for test in replay pools; do gcc -o "$out/$test" "$out/$test.o" "${objects[@]}" -lm; done

"$out/pools"
"$out/replay" "${files[@]}"

# The comparison must be able to fail: a wrong seed, a wrong outcome and a missing roll are all found.
notices() {     # GOLDEN_FILE SED_SCRIPT
    sed "$2" "tests/parity/golden_rolls/$1.jsonl" > "$out/$1.jsonl"
    if cmp -s "tests/parity/golden_rolls/$1.jsonl" "$out/$1.jsonl"; then echo "FAIL: '$2' changes nothing in $1" >&2; exit 1; fi
    if "$out/replay" "$out/$1.jsonl" > /dev/null; then echo "FAIL: not noticed in $1: $2" >&2; exit 1; fi
}
notices madness 's/"seed":"./"seed":"9/'
notices ectoplasm 's/+negative/+foil/'
notices hook 's/"k":"hook"/"k":"hooked"/'
echo "deliberate failures: 3 of 3 noticed"
