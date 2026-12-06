#!/usr/bin/env bash
#
# Automated testing suite for brute force suffix array construction algorithm, .sa32 format, sa_dump, sa_diff
# Most of these are error case tests: incorrect suffix arrays/hashes, missing files, etc.
#
# usage: sa_format_test.sh <directory holding the built tools: sa_build, sa_dump, sa_diff>

set -uo pipefail

BIN="${1:?usage: sa_format_test.sh <bin dir>}"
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

# Asserts that a command exits with a specific status.
expect_status() {
  local want="$1" name="$2"; shift 2
  local out status
  out="$("$@" 2>&1)"; status=$?
  if [ "$status" -eq "$want" ]; then ok "$name"; else
    no "$name" "expected exit $want, got $status: $(printf '%s' "$out" | head -2 | tr '\n' ' ')"
  fi
}

# Asserts that a command fails AND that its message mentions a given phrase, so
# we are testing the specific check rather than any old failure.
expect_rejected() {
  local phrase="$1" name="$2"; shift 2
  local out status
  out="$("$@" 2>&1)"; status=$?
  if [ "$status" -eq 0 ]; then
    no "$name" "command unexpectedly succeeded"
  elif printf '%s' "$out" | grep -qi -- "$phrase"; then
    ok "$name"
  else
    no "$name" "message did not mention '$phrase': $(printf '%s' "$out" | head -2 | tr '\n' ' ')"
  fi
}

# Asserts the SA entries printed for a text equal an expected space-separated list. (brute force is default algorithm for sa_build)
# Checks the sa_dump readout for .sa32 file to match expected
expect_sa() {
  local text="$1" want="$2" name="$3"
  printf '%s' "$text" > "$WORK/t"
  "$BUILD" --out="$WORK/t.sa32" "$WORK/t" > /dev/null 2>&1
  local got
  got="$("$DUMP" --limit=0 "$WORK/t.sa32" | awk 'f {printf "%s%s", sep, $2; sep=" "} /^ *i  *SA\[i\]/ {f=1}')"
  if [ "$got" = "$want" ]; then ok "$name"; else no "$name" "want [$want], got [$got]"; fi
}

echo "== brute-force reference against hand-checked answers =="
expect_sa 'banana'      '5 3 1 0 4 2'            'SA(banana)'
expect_sa 'mississippi' '10 7 4 1 0 9 8 6 3 5 2' 'SA(mississippi)'
expect_sa 'a'           '0'                      'SA(a)'
expect_sa 'aaaa'        '3 2 1 0'                'SA(aaaa) -- equal-character run'
expect_sa 'ab'          '0 1'                    'SA(ab)'
expect_sa 'ba'          '1 0'                    'SA(ba)'

echo "== empty text =="
: > "$WORK/empty"
"$BUILD" --out="$WORK/empty.sa32" "$WORK/empty" > /dev/null 2>&1
size="$(stat -c%s "$WORK/empty.sa32" 2>/dev/null || echo missing)"
if [ "$size" = "32" ]; then ok "empty text yields a 32-byte header-only file"; else
  no "empty text yields a 32-byte header-only file" "file size is $size"
fi
expect_status 0 "empty file reopens cleanly" "$DUMP" "$WORK/empty.sa32"

echo "== round trip on real corpus text =="
CORPUS="${SAC_DATA_DIR:-$(cd "$(dirname "$0")/.." && pwd)/data}/corpus"
if [ -f "$CORPUS/dna.1MB" ]; then
  if "$BUILD" --prefix=256K --out="$WORK/dna.sa32" "$CORPUS/dna.1MB" > /dev/null; then
    ok "build 256 KiB of dna.1MB"
  else
    no "build 256 KiB of dna.1MB"
  fi
  expect_status 0 "dump verifies its own hash" "$DUMP" --header-only "$WORK/dna.sa32"
  expect_status 0 "diff against itself is identical" "$DIFF" "$WORK/dna.sa32" "$WORK/dna.sa32"
  # The text hash is over the same prefix the array was built from.
  head -c 262144 "$CORPUS/dna.1MB" > "$WORK/dna.prefix"
  expect_status 0 "dump accepts the matching text" \
    "$DUMP" --header-only --text="$WORK/dna.prefix" "$WORK/dna.sa32"
  expect_rejected 'not built from' "dump rejects a mismatched text" \
    "$DUMP" --header-only --text="$CORPUS/dna.1MB" "$WORK/dna.sa32"
else
  echo "  skip  corpus tests (no $CORPUS/dna.1MB; run scripts/get_corpus.sh fetch dna 1MB)"
fi

echo "== rejection cases =="
printf 'mississippi' > "$WORK/m"
"$BUILD" --out="$WORK/m.sa32" "$WORK/m" > /dev/null

#Corrupts sa32 file output and checks tool outputs
cp "$WORK/m.sa32" "$WORK/corrupt.sa32"
printf '\xff' | dd of="$WORK/corrupt.sa32" bs=1 seek=36 conv=notrunc status=none
expect_rejected 'hash mismatch' "a flipped entry byte fails the hash check" \
  "$DUMP" --header-only "$WORK/corrupt.sa32"
expect_status 0 "--no-verify opts out of the hash check" \
  "$DUMP" --header-only --no-verify "$WORK/corrupt.sa32"

cp "$WORK/m.sa32" "$WORK/short.sa32"
truncate -s -4 "$WORK/short.sa32"
expect_rejected 'truncated or corrupt' "a truncated file fails the size check" \
  "$DUMP" --header-only "$WORK/short.sa32"

cp "$WORK/m.sa32" "$WORK/magic.sa32"
printf 'XXXX' | dd of="$WORK/magic.sa32" bs=1 seek=0 conv=notrunc status=none
expect_rejected 'bad magic' "a foreign file is rejected on magic" \
  "$DUMP" --header-only "$WORK/magic.sa32"

expect_rejected 'bad magic' "a plain text file is rejected on magic" \
  "$DUMP" --header-only "$CORPUS/dna.1MB"

cp "$WORK/m.sa32" "$WORK/version.sa32"
printf '\x63' | dd of="$WORK/version.sa32" bs=1 seek=4 conv=notrunc status=none
expect_rejected 'format version' "an unknown format version is rejected" \
  "$DUMP" --header-only "$WORK/version.sa32"

cp "$WORK/m.sa32" "$WORK/width.sa32"
printf '\x08' | dd of="$WORK/width.sa32" bs=1 seek=6 conv=notrunc status=none
expect_rejected 'byte indices' "a 64-bit array is rejected by a 32-bit build" \
  "$DUMP" --header-only "$WORK/width.sa32"

cp "$WORK/m.sa32" "$WORK/flags.sa32"
printf '\x01' | dd of="$WORK/flags.sa32" bs=1 seek=7 conv=notrunc status=none
expect_rejected 'unknown flags' "unknown flags are rejected" \
  "$DUMP" --header-only "$WORK/flags.sa32"

head -c 16 "$WORK/m.sa32" > "$WORK/stub.sa32"
expect_rejected 'shorter than' "a file too short for a header is rejected" \
  "$DUMP" --header-only "$WORK/stub.sa32"

#Checks difference of suffix arrays between banana and misssissippi
echo "== sa_diff =="
printf 'banana' > "$WORK/b"
"$BUILD" --out="$WORK/b.sa32" "$WORK/b" > /dev/null
# Exit 2, not 1: arrays of different texts are not comparable, which is an error
# rather than a finding of difference.
expect_status 2 "arrays of different texts are an error, not a difference" \
  "$DIFF" "$WORK/m.sa32" "$WORK/b.sa32"

# Two arrays of the same text, one deliberately altered: swap entries 0 and 1 and
# repair the hash by rebuilding the header through a fresh write.
cp "$WORK/m.sa32" "$WORK/m2.sa32"
python3 -I - "$WORK/m2.sa32" <<'PY'
import struct, sys
p = sys.argv[1]
d = bytearray(open(p, 'rb').read())
a = struct.unpack_from('<i', d, 32)[0]
b = struct.unpack_from('<i', d, 36)[0]
struct.pack_into('<i', d, 32, b)
struct.pack_into('<i', d, 36, a)
# Recompute the entry hash so the test exercises the comparison, not the hash.
FNV_PRIME, FNV_OFF = 0x100000001b3, 0xcbf29ce484222325
M = (1 << 64) - 1
def hash_bytes(buf):
    h = (FNV_OFF ^ (len(buf) * FNV_PRIME)) & M
    i = 0
    while i + 8 <= len(buf):
        h = ((h ^ int.from_bytes(buf[i:i+8], 'little')) * FNV_PRIME) & M
        i += 8
    while i < len(buf):
        h = ((h ^ buf[i]) * FNV_PRIME) & M
        i += 1
    h ^= h >> 30; h = (h * 0xbf58476d1ce4e5b9) & M
    h ^= h >> 27; h = (h * 0x94d049bb133111eb) & M
    h ^= h >> 31
    return h
struct.pack_into('<Q', d, 16, hash_bytes(d[32:]))
open(p, 'wb').write(d)
PY
expect_status 1 "differing arrays of the same text exit 1" \
  "$DIFF" "$WORK/m.sa32" "$WORK/m2.sa32"
# Capture first, then grep: piping a command that exits non-zero into grep makes
# the pipeline status non-zero under `pipefail`, regardless of what grep found.
diff_out="$("$DIFF" "$WORK/m.sa32" "$WORK/m2.sa32" 2>&1)"
if printf '%s' "$diff_out" | grep -q 'first at i=0'; then
  ok "sa_diff reports the first differing index"
else
  no "sa_diff reports the first differing index" "output was: $diff_out"
fi
expect_status 2 "a missing file is an error, not a difference" \
  "$DIFF" "$WORK/m.sa32" "$WORK/does-not-exist.sa32"

# The brute-force suffix arrays builder is cross checked with Python 
# implementation on corpus text.
# Python's bytes comparison is unsigned. `english` text has (bytes >= 0x80)
# will fail if c++ memcmp in brute force was replaced by signed comparison.
echo "== cross-check against an independent implementation =="
if command -v python3 > /dev/null 2>&1; then
  for ds in dna english; do
    if [ ! -f "$CORPUS/$ds.1MB" ]; then
      echo "  skip  $ds cross-check (no $CORPUS/$ds.1MB)"
      continue
    fi
    head -c 4000 "$CORPUS/$ds.1MB" > "$WORK/$ds.4k"
    "$BUILD" --out="$WORK/$ds.4k.sa32" "$WORK/$ds.4k" > /dev/null
    "$DUMP" --limit=0 "$WORK/$ds.4k.sa32" \
      | awk 'f {print $2} /^ *i  *SA\[i\]/ {f=1}' > "$WORK/$ds.mine"
    python3 -I -c "
import sys
t = open(sys.argv[1], 'rb').read()
print('\n'.join(str(i) for i in sorted(range(len(t)), key=lambda i: t[i:])))
" "$WORK/$ds.4k" > "$WORK/$ds.ref"
    if diff -q "$WORK/$ds.mine" "$WORK/$ds.ref" > /dev/null; then
      ok "brute force matches an independent sort on 4 KiB of $ds"
    else
      no "brute force matches an independent sort on 4 KiB of $ds" \
         "$(diff "$WORK/$ds.mine" "$WORK/$ds.ref" | head -4 | tr '\n' ' ')"
    fi
  done
else
  echo "  skip  cross-check (no python3)"
fi

echo "== naive size cap =="
if [ -f "$CORPUS/dna.5MB" ]; then
  expect_rejected 'cap' "naive refuses a 2 MiB input without --force" \
    "$BUILD" --prefix=2M "$CORPUS/dna.5MB"
else
  echo "  skip  size cap test (no $CORPUS/dna.5MB)"
fi

printf '\n%d passed, %d failed\n' "$pass" "$fail"
[ "$fail" -eq 0 ]
