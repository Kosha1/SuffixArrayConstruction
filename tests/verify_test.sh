#!/usr/bin/env bash
#
# Tests the sa_verify command line tool.
#
# The logic of the verifier's algorithm is tested exhaustively by verify_exhaustive
# These tests cover the cli tool: exit codes, hash checks, prefix handling, missing files
# Confirms that suffix arrays produced by all algorithms pass an independent check
# rather than just matching each other.
#
# usage: verify_test.sh <directory holding the built tools>

set -uo pipefail

BIN="${1:?usage: verify_test.sh <bin dir>}"
BUILD="${BIN}/sa_build"
VERIFY="${BIN}/sa_verify"

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

pass=0
fail=0
ok() { printf '  ok    %s\n' "$1"; pass=$((pass + 1)); }
no() { printf '  FAIL  %s\n' "$1"; [ -n "${2:-}" ] && printf '        %s\n' "$2"; fail=$((fail + 1)); }

expect_status() {
  local want="$1" name="$2"; shift 2
  local out status
  out="$("$@" 2>&1)"; status=$?
  if [ "$status" -eq "$want" ]; then ok "$name"; else
    no "$name" "expected exit $want, got $status: $(printf '%s' "$out" | head -2 | tr '\n' ' ')"
  fi
}

CORPUS="${SAC_DATA_DIR:-$(cd "$(dirname "$0")/.." && pwd)/data}/corpus"

# test sa_verify against hand picked strings
echo "== arrays from every builder pass an independent check =="
for text in mississippi banana aaaa abab; do
  printf '%s' "$text" > "$WORK/t"
  for algo in naive sais-naive sais-opt skew-naive skew-opt divsufsort libsais; do
    "$BUILD" --algo="$algo" --out="$WORK/$algo.sa32" "$WORK/t" > /dev/null 2>&1
    expect_status 0 "$algo on '$text'" "$VERIFY" "$WORK/t" "$WORK/$algo.sa32"
  done
done

echo "== empty text =="
: > "$WORK/empty"
"$BUILD" --out="$WORK/empty.sa32" "$WORK/empty" > /dev/null 2>&1
expect_status 0 "an empty text verifies" "$VERIFY" "$WORK/empty" "$WORK/empty.sa32"

# test sa_verify against 256 KiB prefixes of corpus text
echo "== corpus text =="
for ds in dna english; do
  src="$CORPUS/$ds.1MB"
  if [ ! -f "$src" ]; then
    echo "  skip  $ds (no $src)"
    continue
  fi
  head -c 262144 "$src" > "$WORK/$ds.prefix"
  for algo in sais-naive sais-opt skew-naive skew-opt divsufsort libsais; do
    "$BUILD" --algo="$algo" --prefix=256K --out="$WORK/$ds.$algo.sa32" "$src" > /dev/null 2>&1
    expect_status 0 "$algo on 256 KiB of $ds" \
      "$VERIFY" "$WORK/$ds.prefix" "$WORK/$ds.$algo.sa32"
  done
  # Same thing via --prefix instead of a pre-cut file.
  expect_status 0 "--prefix matches a pre-cut text on $ds" \
    "$VERIFY" --prefix=256K "$src" "$WORK/$ds.libsais.sa32"
done

echo "== a wrong array is rejected =="
printf 'mississippi' > "$WORK/m"
"$BUILD" --out="$WORK/m.sa32" "$WORK/m" > /dev/null 2>&1

# Swap the first two entries. The entry hash would catch this first, so the
# point of --no-verify-hash here is to make the verifier do the work.
swap_entries() {
  python3 -I - "$1" "$2" "$3" <<'PY'
import struct, sys
path, i, j = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
d = bytearray(open(path, 'rb').read())
oi, oj = 32 + 4 * i, 32 + 4 * j
a = struct.unpack_from('<i', d, oi)[0]
b = struct.unpack_from('<i', d, oj)[0]
struct.pack_into('<i', d, oi, b)
struct.pack_into('<i', d, oj, a)
open(path, 'wb').write(d)
PY
}

cp "$WORK/m.sa32" "$WORK/swapped.sa32"
swap_entries "$WORK/swapped.sa32" 0 1
expect_status 1 "a transposed pair is rejected" \
  "$VERIFY" --no-verify-hash "$WORK/m" "$WORK/swapped.sa32"

out="$("$VERIFY" --no-verify-hash "$WORK/m" "$WORK/swapped.sa32" 2>&1)"
if printf '%s' "$out" | grep -q 'out of order'; then
  ok "the rejection says what is wrong"
else
  no "the rejection says what is wrong" "$out"
fi
if printf '%s' "$out" | grep -q 'SA\[0\] = 7'; then
  ok "the rejection shows the offending suffixes"
else
  no "the rejection shows the offending suffixes" "$out"
fi

cp "$WORK/m.sa32" "$WORK/far.sa32"
swap_entries "$WORK/far.sa32" 3 9
expect_status 1 "a transposition deeper in the array is rejected" \
  "$VERIFY" --no-verify-hash "$WORK/m" "$WORK/far.sa32"

echo "== an array of the wrong text is refused =="
printf 'banana' > "$WORK/b"
expect_status 2 "a mismatched text is an error, not a verdict" \
  "$VERIFY" "$WORK/b" "$WORK/m.sa32"
expect_status 1 "with --skip-text-hash it becomes a length mismatch" \
  "$VERIFY" --skip-text-hash "$WORK/b" "$WORK/m.sa32"

echo "== front end =="
expect_status 2 "a missing .sa32 is an error" "$VERIFY" "$WORK/m" "$WORK/nope.sa32"
expect_status 2 "a missing text is an error" "$VERIFY" "$WORK/nope" "$WORK/m.sa32"
expect_status 2 "too few arguments is an error" "$VERIFY" "$WORK/m"
expect_status 2 "an unknown option is an error" "$VERIFY" --nope "$WORK/m" "$WORK/m.sa32"

echo "== sa_build --verify =="
expect_status 0 "sa_build --verify accepts its own output" \
  "$BUILD" --algo=libsais --verify --out="$WORK/v.sa32" "$WORK/m"
out="$("$BUILD" --algo=libsais --verify "$WORK/m" 2>&1)"
if printf '%s' "$out" | grep -q 'verified'; then
  ok "sa_build --verify reports the check"
else
  no "sa_build --verify reports the check" "$out"
fi

printf '\n%d passed, %d failed\n' "$pass" "$fail"
[ "$fail" -eq 0 ]
