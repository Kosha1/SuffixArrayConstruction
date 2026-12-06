#!/usr/bin/env bash
#
# Tests all implemented sa construction algorithms on short hand-checked strings
# and 256 KiB corpus texts against the brute force sa construction reference.
#
# In addition, checks that the two external libraries (libsais and libdivsufsort)
# are built single threaded. Avoids benchmark comparison with OpenMP baselines
# that depend on cpu core count.
#
# usage: baseline_test.sh <directory holding the built tools>

set -uo pipefail

BIN="${1:?usage: baseline_test.sh <bin dir>}"
BUILD="${BIN}/sa_build"
DUMP="${BIN}/sa_dump"
DIFF="${BIN}/sa_diff"

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

#Test Pass/Fail Helper Functions
pass=0
fail=0
ok() { printf '  ok    %s\n' "$1"; pass=$((pass + 1)); }
no() { printf '  FAIL  %s\n' "$1"; [ -n "${2:-}" ] && printf '        %s\n' "$2"; fail=$((fail + 1)); }

ALGOS="naive sais-naive sais-opt skew-naive skew-opt divsufsort libsais"
BASELINES="sais-naive sais-opt skew-naive skew-opt divsufsort libsais"

# Prints a suffix array as a comma-separated list.
entries() {
  "$DUMP" --limit=0 "$1" | awk 'f {printf "%s%s", sep, $2; sep=","} /^ *i  *SA\[i\]/ {f=1}'
}

echo "== every algorithm reproduces hand-checked answers =="
# Shapes chosen to exercise what induced sorting is fragile about: a run of one
# character, strict periodicity, and a text whose last character is the smallest.
while read -r text want; do
  printf '%s' "$text" > "$WORK/t"
  for algo in $ALGOS; do
    if ! "$BUILD" --algo="$algo" --out="$WORK/$algo.sa32" "$WORK/t" > /dev/null 2>&1; then
      no "$algo on '$text'" "sa_build failed"
      continue
    fi
    got="$(entries "$WORK/$algo.sa32")"
    if [ "$got" = "$want" ]; then ok "$algo on '$text'"; else
      no "$algo on '$text'" "want [$want], got [$got]"
    fi
  done
done <<'CASES'
banana 5,3,1,0,4,2
mississippi 10,7,4,1,0,9,8,6,3,5,2
a 0
aaaa 3,2,1,0
abab 2,0,3,1
ba 1,0
aab 0,1,2
baa 2,1,0
CASES

echo "== empty text =="
: > "$WORK/empty"
for algo in $ALGOS; do
  if "$BUILD" --algo="$algo" --out="$WORK/e.$algo.sa32" "$WORK/empty" > /dev/null 2>&1 &&
     [ "$(stat -c%s "$WORK/e.$algo.sa32")" = "32" ]; then
    ok "$algo accepts an empty text"
  else
    no "$algo accepts an empty text"
  fi
done

echo "== baselines agree with the reference on corpus text =="
CORPUS="${SAC_DATA_DIR:-$(cd "$(dirname "$0")/.." && pwd)/data}/corpus"
for ds in dna english; do
  src="$CORPUS/$ds.1MB"
  if [ ! -f "$src" ]; then
    echo "  skip  $ds (no $src; run scripts/get_corpus.sh fetch $ds 1MB)"
    continue
  fi
  # 256 KiB keeps the brute-force leg quick while still being real text.
  for algo in $ALGOS; do
    "$BUILD" --algo="$algo" --prefix=256K --out="$WORK/$ds.$algo.sa32" "$src" > /dev/null 2>&1
  done
  for algo in $BASELINES; do
    if "$DIFF" "$WORK/$ds.naive.sa32" "$WORK/$ds.$algo.sa32" > /dev/null 2>&1; then
      ok "$algo matches the reference on 256 KiB of $ds"
    else
      no "$algo matches the reference on 256 KiB of $ds" \
         "$("$DIFF" --text="$src" --max-report=2 "$WORK/$ds.naive.sa32" "$WORK/$ds.$algo.sa32" 2>&1 | head -4 | tr '\n' ' ')"
    fi
  done
done

#Searches for OpenMP symbols in libraries
echo "== the baselines are built single-threaded =="
# The tools live in <build>/tools, so the build root is one level up, and the
# fetched archives are under <build>/_deps.
BUILD_ROOT="$(cd "$BIN/.." && pwd)"
found_any=0
for lib in "$BUILD_ROOT"/_deps/*/lib*.a "$BUILD_ROOT"/_deps/*/lib/lib*.a; do
  [ -f "$lib" ] || continue
  found_any=1
  count="$(nm -u "$lib" 2>/dev/null | grep -c 'GOMP_\|^ *U omp_')"
  if [ "$count" = "0" ]; then
    ok "$(basename "$lib") has no OpenMP symbols"
  else
    no "$(basename "$lib") has no OpenMP symbols" "found $count"
  fi
done
if [ "$found_any" = "0" ]; then
  no "baseline archives found under $BUILD_ROOT/_deps" "nothing matched"
fi

if ldd "$BUILD" 2>/dev/null | grep -qi 'omp'; then
  no "sa_build links no OpenMP runtime" "$(ldd "$BUILD" | grep -i omp)"
else
  ok "sa_build links no OpenMP runtime"
fi

echo "== pinned versions are recorded =="
if [ -f "$BUILD_ROOT/baseline_versions.txt" ] &&
   grep -q '^divsufsort [0-9a-f]\{40\}$' "$BUILD_ROOT/baseline_versions.txt" &&
   grep -q '^libsais [0-9a-f]\{40\}$' "$BUILD_ROOT/baseline_versions.txt"; then
  ok "both baselines are pinned to full commit hashes"
else
  no "both baselines are pinned to full commit hashes" \
     "check $BUILD_ROOT/baseline_versions.txt"
fi

echo "== front end =="
printf 'banana' > "$WORK/b"
out="$("$BUILD" --algo=nope "$WORK/b" 2>&1)"
if [ $? -ne 0 ] && printf '%s' "$out" | grep -q 'unknown algorithm'; then
  ok "an unknown --algo is rejected"
else
  no "an unknown --algo is rejected" "$out"
fi

# The size cap belongs to 'naive' alone; the baselines are linear.
if [ -f "$CORPUS/dna.5MB" ]; then
  if "$BUILD" --algo=libsais --prefix=2M "$CORPUS/dna.5MB" > /dev/null 2>&1; then
    ok "the naive size cap does not apply to libsais"
  else
    no "the naive size cap does not apply to libsais"
  fi
fi

printf '\n%d passed, %d failed\n' "$pass" "$fail"
[ "$fail" -eq 0 ]
