#!/usr/bin/env bash
#
# Fetch Pizza&Chili texts and derive the smaller rungs of the size ladder.
#
# Downloads are streamed through gunzip so the compressed copy never touches
# disk. Every file is recorded in corpus.sha256 (tracked in git) on first fetch
# and verified against it afterwards, so a truncated download or a silently
# changed upstream file is caught rather than benchmarked.
#
# The Pisa mirror (pizzachili.di.unipi.it) is frequently unreachable; only the
# Chile host is used.

set -euo pipefail

readonly BASE_URL="https://pizzachili.dcc.uchile.cl/texts"
readonly REPO_ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
readonly CORPUS_DIR="${SAC_DATA_DIR:-${REPO_ROOT}/data}/corpus"
readonly MANIFEST="${REPO_ROOT}/corpus.sha256"

# Sizes Pizza&Chili publishes directly, smallest first. Anything else is cut
# locally from the smallest native file that is large enough -- the published
# files are themselves prefixes of the full text, so this is equivalent (the
# `check` command asserts it).
readonly NATIVE_DNA="50MB 100MB 200MB full"
readonly NATIVE_ENGLISH="50MB 100MB 200MB 1024MB full"

# Default ladder. 200MB is the largest size that fits a 32-bit suffix array in
# ~4 GB of usable RAM (200 MB text + 800 MB SA + algorithm workspace).
readonly LADDER_SIZES="1MB 5MB 10MB 50MB 100MB 200MB"
readonly LADDER_DATASETS="dna english"

die() { printf 'get_corpus: %s\n' "$*" >&2; exit 1; }
info() { printf '  %s\n' "$*" >&2; }

usage() {
  cat >&2 <<'EOF'
usage: scripts/get_corpus.sh <command> [args]

commands:
  fetch <dataset> <size>...  download or derive specific texts
  ladder                     fetch the default ladder (dna + english, 1..200MB)
  list                       show which texts are present and verified
  check                      assert that each text is a prefix of the larger ones
  hash                       add missing manifest entries for files already present

datasets   dna | english
sizes      1MB 5MB 10MB 50MB 100MB 200MB    (english also: 1024MB; both: full)
           "MB" means 2^20 bytes, matching Pizza&Chili's own naming.

Texts land in ${SAC_DATA_DIR:-<repo>/data}/corpus/ and are never committed.
EOF
}

# --- dataset metadata -------------------------------------------------------

remote_dir_for() {
  case "$1" in
    dna) printf 'dna' ;;
    english) printf 'nlang' ;;
    *) die "unknown dataset '$1' (expected dna or english)" ;;
  esac
}

native_sizes_for() {
  case "$1" in
    dna) printf '%s' "$NATIVE_DNA" ;;
    english) printf '%s' "$NATIVE_ENGLISH" ;;
    *) die "unknown dataset '$1'" ;;
  esac
}

# Byte count for a size token; "full" has no a priori size and yields 0.
size_bytes() {
  case "$1" in
    full) printf '0' ;;
    *MB)
      local n="${1%MB}"
      [[ "$n" =~ ^[0-9]+$ ]] || die "bad size token '$1'"
      printf '%s' $(( n * 1048576 ))
      ;;
    *) die "bad size token '$1' (expected e.g. 10MB or full)" ;;
  esac
}

# Validates a size token in the current shell. size_bytes() also rejects bad
# tokens, but it is normally called inside $(...) where die() cannot stop the
# script -- so arguments are checked here, up front, instead.
validate_size() {
  case "$1" in
    full) return 0 ;;
    *MB)
      local n="${1%MB}"
      if [[ "$n" =~ ^[0-9]+$ ]] && (( n > 0 )); then return 0; fi
      ;;
  esac
  die "bad size token '$1' (expected e.g. 10MB or full)"
}

is_native() {
  local dataset="$1" size="$2" s
  for s in $(native_sizes_for "$dataset"); do
    [[ "$s" == "$size" ]] && return 0
  done
  return 1
}

# Smallest native size that is a strict superset of the requested prefix.
native_base_for() {
  local dataset="$1" want
  want="$(size_bytes "$2")"
  local s
  for s in $(native_sizes_for "$dataset"); do
    [[ "$s" == "full" ]] && continue
    if (( $(size_bytes "$s") >= want )); then printf '%s' "$s"; return 0; fi
  done
  printf 'full'
}

local_name() {
  local dataset="$1" size="$2"
  if [[ "$size" == "full" ]]; then printf '%s.full' "$dataset"; else printf '%s.%s' "$dataset" "$size"; fi
}

url_for() {
  local dataset="$1" size="$2" dir
  dir="$(remote_dir_for "$dataset")"
  if [[ "$size" == "full" ]]; then
    printf '%s/%s/%s.gz' "$BASE_URL" "$dir" "$dataset"
  else
    printf '%s/%s/%s.%s.gz' "$BASE_URL" "$dir" "$dataset" "$size"
  fi
}

# --- manifest ---------------------------------------------------------------

manifest_hash_for() {
  [[ -f "$MANIFEST" ]] || return 1
  awk -v want="$1" '$2 == want { print $1; found=1 } END { exit !found }' "$MANIFEST"
}

file_hash() { sha256sum "$1" | cut -d' ' -f1; }

manifest_record() {
  local name="$1" hash="$2"
  touch "$MANIFEST"
  # Keep the manifest sorted by name so diffs stay readable.
  local tmp="${MANIFEST}.tmp.$$"
  { grep -v -E "[[:space:]]${name}\$" "$MANIFEST" || true; printf '%s  %s\n' "$hash" "$name"; } \
    | sort -k2,2 > "$tmp"
  mv "$tmp" "$MANIFEST"
}

# Verifies a present file against the manifest, recording it if it is new.
verify_or_record() {
  local name="$1" path="${CORPUS_DIR}/$1" actual expected
  actual="$(file_hash "$path")"
  if expected="$(manifest_hash_for "$name")"; then
    if [[ "$actual" != "$expected" ]]; then
      die "$name fails its manifest hash
  expected $expected
  actual   $actual
  Delete ${path} and re-fetch, or update ${MANIFEST} deliberately."
    fi
    info "verified $name against manifest"
  else
    manifest_record "$name" "$actual"
    info "recorded $name in $(basename "$MANIFEST")"
  fi
}

# --- fetching ---------------------------------------------------------------

download_native() {
  local dataset="$1" size="$2" name path url tmp
  name="$(local_name "$dataset" "$size")"
  path="${CORPUS_DIR}/${name}"
  url="$(url_for "$dataset" "$size")"
  tmp="${path}.part"

  info "downloading ${url}"
  if ! curl -fsSL --retry 3 --retry-delay 2 "$url" | gunzip -c > "$tmp"; then
    rm -f "$tmp"
    die "download or decompression of ${url} failed"
  fi
  mv "$tmp" "$path"

  local got want
  got="$(stat -c%s "$path")"
  want="$(size_bytes "$size")"
  if (( want != 0 && got != want )); then
    info "note: ${name} is ${got} bytes, not the ${want} implied by its name;"
    info "      derived prefixes still use powers of 2^20"
  fi
  info "wrote ${path} (${got} bytes)"
}

derive_prefix() {
  local dataset="$1" size="$2" base base_name name path want tmp
  base="$(native_base_for "$dataset" "$size")"
  base_name="$(local_name "$dataset" "$base")"
  name="$(local_name "$dataset" "$size")"
  path="${CORPUS_DIR}/${name}"
  want="$(size_bytes "$size")"

  if [[ ! -f "${CORPUS_DIR}/${base_name}" ]]; then
    info "${name} needs ${base_name}; fetching that first"
    fetch_one "$dataset" "$base"
  fi

  local base_size
  base_size="$(stat -c%s "${CORPUS_DIR}/${base_name}")"
  (( base_size >= want )) || die "${base_name} is only ${base_size} bytes; cannot cut ${want}"

  tmp="${path}.part"
  head -c "$want" "${CORPUS_DIR}/${base_name}" > "$tmp"
  mv "$tmp" "$path"
  info "cut ${path} (${want} bytes) from ${base_name}"
}

fetch_one() {
  local dataset="$1" size="$2" name path
  name="$(local_name "$dataset" "$size")"
  path="${CORPUS_DIR}/${name}"

  if [[ "$size" == "full" || "$size" == "1024MB" ]]; then
    if [[ "${SAC_ALLOW_HUGE:-0}" != "1" ]]; then
      die "${name} needs >4 GB of RAM for a 32-bit suffix array and will not fit
  this machine's ~4 GB of usable memory. Set SAC_ALLOW_HUGE=1 to fetch anyway."
    fi
  fi

  mkdir -p "$CORPUS_DIR"
  if [[ -f "$path" ]]; then
    info "${name} already present"
  elif is_native "$dataset" "$size"; then
    download_native "$dataset" "$size"
  else
    derive_prefix "$dataset" "$size"
  fi
  verify_or_record "$name"
}

# --- commands ---------------------------------------------------------------

cmd_fetch() {
  (( $# >= 2 )) || die "fetch needs a dataset and at least one size"
  local dataset="$1"; shift
  remote_dir_for "$dataset" >/dev/null  # rejects an unknown dataset up front
  local size
  for size in "$@"; do validate_size "$size"; done
  for size in "$@"; do
    printf '%s %s:\n' "$dataset" "$size" >&2
    fetch_one "$dataset" "$size"
  done
}

cmd_ladder() {
  local dataset size
  for dataset in $LADDER_DATASETS; do
    for size in $LADDER_SIZES; do
      printf '%s %s:\n' "$dataset" "$size" >&2
      fetch_one "$dataset" "$size"
    done
  done
}

cmd_list() {
  printf '%-18s %14s  %s\n' TEXT BYTES STATUS
  local dataset size name path status
  for dataset in $LADDER_DATASETS; do
    for size in $LADDER_SIZES 1024MB full; do
      [[ "$dataset" == dna && "$size" == 1024MB ]] && continue
      name="$(local_name "$dataset" "$size")"
      path="${CORPUS_DIR}/${name}"
      if [[ ! -f "$path" ]]; then
        printf '%-18s %14s  %s\n' "$name" - absent
        continue
      fi
      if expected="$(manifest_hash_for "$name" 2>/dev/null)"; then
        if [[ "$(file_hash "$path")" == "$expected" ]]; then status=verified; else status='HASH MISMATCH'; fi
      else
        status='present, unhashed'
      fi
      printf '%-18s %14s  %s\n' "$name" "$(stat -c%s "$path")" "$status"
    done
  done
  printf '\ncorpus dir %s\nmanifest   %s\n' "$CORPUS_DIR" "$MANIFEST"
}

# Asserts the assumption that lets us cut prefixes locally: every published
# text is a prefix of every larger published text of the same dataset.
cmd_check() {
  local dataset sizes a b pa pb na nb checked=0
  for dataset in $LADDER_DATASETS; do
    sizes=()
    for b in $LADDER_SIZES 1024MB full; do
      [[ -f "${CORPUS_DIR}/$(local_name "$dataset" "$b")" ]] && sizes+=("$b")
    done
    (( ${#sizes[@]} >= 2 )) || continue
    for ((i = 0; i < ${#sizes[@]}; ++i)); do
      for ((j = i + 1; j < ${#sizes[@]}; ++j)); do
        na="$(local_name "$dataset" "${sizes[i]}")"
        nb="$(local_name "$dataset" "${sizes[j]}")"
        pa="${CORPUS_DIR}/${na}"; pb="${CORPUS_DIR}/${nb}"
        (( $(stat -c%s "$pa") <= $(stat -c%s "$pb") )) || continue
        if head -c "$(stat -c%s "$pa")" "$pb" | cmp -s - "$pa"; then
          printf 'ok    %s is a prefix of %s\n' "$na" "$nb"
        else
          printf 'FAIL  %s is NOT a prefix of %s\n' "$na" "$nb"
          exit 1
        fi
        checked=$((checked + 1))
      done
    done
  done
  (( checked > 0 )) || printf 'nothing to compare (need two texts of one dataset)\n'
}

cmd_hash() {
  local f name
  shopt -s nullglob
  for f in "${CORPUS_DIR}"/*; do
    [[ -f "$f" ]] || continue
    [[ "$f" == *.part ]] && continue
    name="$(basename "$f")"
    verify_or_record "$name"
  done
}

main() {
  (( $# >= 1 )) || { usage; exit 2; }
  local cmd="$1"; shift
  case "$cmd" in
    fetch) cmd_fetch "$@" ;;
    ladder) cmd_ladder ;;
    list) cmd_list ;;
    check) cmd_check ;;
    hash) cmd_hash ;;
    -h|--help|help) usage ;;
    *) usage; exit 2 ;;
  esac
}

main "$@"
