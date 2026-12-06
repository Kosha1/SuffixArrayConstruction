#!/usr/bin/env bash
#
# Timing benchmarks for suffix array construction (using sa_build executable).
#
# Setup of the benchmarks
#
#   1. Checks that sa outputs of all algorithms agree (unless --no-verify)
#   2. For every input text, discards first round from all algorithms (warm up)
#   3. For every input text, interleaves all algorithm types back to back
#   4. Max Memory (Resident Set Size RSS) measured using /usr/bin/time in separate
#      runs after timing
#
# Ref in table is the first algorithm listed
#
# It also refuses to measure a build that cannot give meaningful timings, and
# says whether the laptop is on AC, since on battery everything is ~26% slower.
#
# usage: scripts/bench.sh [options] [text...]

set -uo pipefail

readonly REPO_ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
readonly CORPUS_DIR="${SAC_DATA_DIR:-${REPO_ROOT}/data}/corpus"

PRESET="clang-opt"
ALGOS="sais-naive,sais-opt,libsais"
ROUNDS=3
CSV=""
PREFIX=""
DO_VERIFY=1
FORCE=0

die() { printf 'bench: %s\n' "$*" >&2; exit 1; }
warn() { printf 'bench: WARNING -- %s\n' "$*" >&2; }

usage() {
  cat >&2 <<'EOF'
usage: scripts/bench.sh [options] [text...]

options:
  --preset=NAME    build directory to measure, under build/ (default clang-opt)
  --algos=LIST     comma-separated algorithms
                   (default sais-naive,sais-opt,libsais)
  --rounds=N       timed rounds after the discarded warm-up (default 3)
  --prefix=N       measure only the first N bytes of each text
  --csv=FILE       append results as CSV (text,algo,best_s,median_s,spread_pct,rss_kb)
  --no-verify      skip the agreement check between algorithms
  --force          measure even if the build looks unsuitable
  -h, --help       show this message

With no text arguments, every rung of the ladder present under
  data/corpus/
is measured, smallest first.

Reported per algorithm: best and median of N timed rounds, the spread between
them, and peak RSS. Treat a spread above ~2% as a sign that something else was
running; differences smaller than the spread are not results.
EOF
}

for arg in "$@"; do
  case "$arg" in
    --preset=*) PRESET="${arg#*=}" ;;
    --algos=*) ALGOS="${arg#*=}" ;;
    --rounds=*) ROUNDS="${arg#*=}" ;;
    --prefix=*) PREFIX="${arg#*=}" ;;
    --csv=*) CSV="${arg#*=}" ;;
    --no-verify) DO_VERIFY=0 ;;
    --force) FORCE=1 ;;
    -h|--help) usage; exit 0 ;;
    -*) usage; die "unknown option '$arg'" ;;
    *) ;;  # text arguments, collected below
  esac
done

TEXTS=()
for arg in "$@"; do
  case "$arg" in
    -*) ;;
    *) TEXTS+=("$arg") ;;
  esac
done

[[ "$ROUNDS" =~ ^[0-9]+$ ]] && (( ROUNDS >= 1 )) || die "--rounds must be a positive integer"

readonly BIN_DIR="${REPO_ROOT}/build/${PRESET}/tools"
readonly SA_BUILD="${BIN_DIR}/sa_build"
readonly SA_DIFF="${BIN_DIR}/sa_diff"
readonly BUILD_CONFIG="${REPO_ROOT}/build/${PRESET}/build_config.txt"

# --- preflight ---------------------------------------------------------------

[[ -x "$SA_BUILD" ]] || die "no sa_build at $SA_BUILD
  configure and build it first:  cmake --preset $PRESET && cmake --build --preset $PRESET"

config_value() {
  [[ -f "$BUILD_CONFIG" ]] || return 1
  awk -v k="$1" '$1 == k { print $2 }' "$BUILD_CONFIG"
}

#Check existence and suitability of compiled executables
unsuitable=""
if build_type="$(config_value build_type)"; then
  [[ "$build_type" == "Release" ]] ||
    unsuitable="${unsuitable}  build type is ${build_type}, not Release (unoptimized)
"
  [[ "$(config_value sac_profile)" == "ON" ]] &&
    unsuitable="${unsuitable}  SAC_PROFILE is ON; the stage timers cost about 9%
"
  [[ "$(config_value sac_asserts)" == "ON" ]] &&
    unsuitable="${unsuitable}  SAC_ASSERTS is ON; assertions run inside the hot loops
"
else
  warn "no build_config.txt in build/${PRESET}; cannot check the build settings"
fi

if [[ -n "$unsuitable" ]]; then
  printf 'bench: this build cannot give meaningful timings:\n%s' "$unsuitable" >&2
  (( FORCE )) || die "refusing to measure it; pass --force to override"
  warn "measuring anyway because --force was given"
fi

# Battery costs about 26%, which swamps every optimisation worth measuring.
ac_state="unknown"
for online in /sys/class/power_supply/A*/online; do
  [[ -f "$online" ]] || continue
  if [[ "$(cat "$online")" == "1" ]]; then ac_state="AC"; else ac_state="BATTERY"; fi
  break
done
[[ "$ac_state" == "BATTERY" ]] && warn "running on battery -- expect everything ~26% slower and the comparison to drift"

# If not texts specified in args, default to whatever rungs of the ladder exist, smallest first.
if (( ${#TEXTS[@]} == 0 )); then
  for sz in 1MB 5MB 10MB 50MB 100MB 200MB; do
    for ds in dna english; do
      [[ -f "${CORPUS_DIR}/${ds}.${sz}" ]] && TEXTS+=("${CORPUS_DIR}/${ds}.${sz}")
    done
  done
  (( ${#TEXTS[@]} )) || die "no corpus found under ${CORPUS_DIR}; run scripts/get_corpus.sh ladder"
fi

IFS=',' read -r -a ALGO_LIST <<< "$ALGOS"
(( ${#ALGO_LIST[@]} )) || die "--algos is empty"

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

prefix_args=()
[[ -n "$PREFIX" ]] && prefix_args+=("--prefix=${PREFIX}")

printf 'preset %s   power %s   rounds %d (+1 discarded)   algos %s\n' \
  "$PRESET" "$ac_state" "$ROUNDS" "$ALGOS"
[[ -f "$BUILD_CONFIG" ]] && printf 'build  %s %s, %s\n' \
  "$(config_value compiler_id)" "$(config_value compiler_version)" \
  "$(awk '/^cxx_flags/ { $1=""; sub(/^ /,""); print }' "$BUILD_CONFIG")"
printf '\n'

[[ -n "$CSV" ]] && [[ ! -f "$CSV" ]] &&
  echo "text,algo,best_s,median_s,spread_pct,rss_kb" > "$CSV"

# --- measurement -------------------------------------------------------------

# One construction; prints the seconds sa_build reports for it.
time_once() {
  local algo="$1" text="$2"
  "$SA_BUILD" --algo="$algo" "${prefix_args[@]+"${prefix_args[@]}"}" "$text" 2>/dev/null \
    | awk '/build time/ { print $3 }'
}

stats() {  # reads seconds on stdin, prints "best median spread_pct"
  python3 -I -c "
import sys
v = sorted(float(x) for x in sys.stdin.read().split())
best, med = v[0], v[len(v)//2]
spread = (v[-1] - v[0]) / v[0] * 100.0 if v[0] else 0.0
print('%.3f %.3f %.1f' % (best, med, spread))
"
}

overall_status=0

for text in "${TEXTS[@]}"; do
  [[ -f "$text" ]] || { warn "no such text: $text"; overall_status=1; continue; }
  name="$(basename "$text")"
  printf '=== %s%s ===\n' "$name" "${PREFIX:+ (first $PREFIX)}"

  # Correctness gate: a faster wrong answer is not a result.
  if (( DO_VERIFY )); then
    ref=""
    agree=1
    for algo in "${ALGO_LIST[@]}"; do
      out="${WORK}/${algo}.sa32"
      if ! "$SA_BUILD" --algo="$algo" "${prefix_args[@]+"${prefix_args[@]}"}" \
             --out="$out" "$text" > /dev/null 2>&1; then
        warn "$algo failed to build an array for $name"
        agree=0; overall_status=1; continue
      fi
      if [[ -z "$ref" ]]; then
        ref="$out"
      elif ! "$SA_DIFF" "$ref" "$out" > /dev/null 2>&1; then
        warn "$algo DISAGREES with ${ALGO_LIST[0]} on $name -- not reporting times"
        agree=0; overall_status=1
      fi
    done
    rm -f "${WORK}"/*.sa32
    if (( ! agree )); then printf '\n'; continue; fi
    printf '  outputs agree\n'
  fi

  # Discarded warm-up: one run of each algorithm, thrown away. The first run of
  # a sequence is systematically slow as the clock ramps from idle.
  for algo in "${ALGO_LIST[@]}"; do
    time_once "$algo" "$text" > /dev/null
  done

  # Timed rounds, interleaved: every algorithm runs once per round, so a drift
  # part-way through the measurement hits all of them rather than just the one
  # that happened to be running.
  declare -A samples=()
  for algo in "${ALGO_LIST[@]}"; do samples["$algo"]=""; done
  for ((r = 0; r < ROUNDS; ++r)); do
    for algo in "${ALGO_LIST[@]}"; do
      samples["$algo"]+="$(time_once "$algo" "$text") "
    done
  done

  printf '  %-12s %9s %9s %8s %10s %8s\n' algo best median spread "peak RSS" "vs ref"
  ref_best=""
  for algo in "${ALGO_LIST[@]}"; do
    read -r best median spread <<< "$(printf '%s' "${samples[$algo]}" | stats)"

    rss="$(/usr/bin/time -f '%M' "$SA_BUILD" --algo="$algo" \
             "${prefix_args[@]+"${prefix_args[@]}"}" "$text" 2>&1 >/dev/null | tail -1)"

    if [[ -z "$ref_best" ]]; then
      ref_best="$best"; ratio="1.00x"
    else
      ratio="$(python3 -I -c "print('%.2fx' % ($best / $ref_best))")"
    fi

    printf '  %-12s %8ss %8ss %7s%% %9s %8s%s\n' \
      "$algo" "$best" "$median" "$spread" "$(python3 -I -c "print('%d MiB' % ($rss/1024))")" \
      "$ratio" "$(python3 -I -c "print('  <-- noisy' if $spread > 2.0 else '')")"

    [[ -n "$CSV" ]] && echo "$name,$algo,$best,$median,$spread,$rss" >> "$CSV"
  done
  unset samples
  printf '\n'
done

# Interleaving note: variants are measured back to back within one invocation of
# this script, never across invocations. Comparing two of its output tables from
# different sessions reintroduces exactly the drift it exists to avoid.
printf 'Differences smaller than the spread column are not results.\n'
[[ -n "$CSV" ]] && printf 'CSV appended to %s\n' "$CSV"
exit "$overall_status"
