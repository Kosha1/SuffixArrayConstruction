#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <string>

#include "common/mapped_file.hpp"

namespace sac {

static_assert(std::endian::native == std::endian::little,
              "the .sa32 format is little-endian only");

// The canonical index type. Kept as one typedef so a 64-bit path is a one-line
// change plus a format version bump; 32 bits covers every input that fits in
// this machine's memory (2^31 entries = 2 GB of text).
using Index = int32_t;

// On-disk layout of a suffix array file (.sa32):
//
//   bytes  0..3    magic "SAIS"
//   bytes  4..5    format version
//   byte   6       index width in bytes (4 or 8)
//   byte   7       flags (reserved, must be zero)
//   bytes  8..15   n, the number of entries
//   bytes 16..23   hash of the entry array
//   bytes 24..31   hash of the text the array was built from
//   bytes 32..     the entries, little-endian
//
// Three things the header buys us:
//
//  * The array starts at offset 32, so it is 8-byte aligned and a reader can
//    mmap the file and use the entries in place. At 200 MB of text the array is
//    800 MB; copying it on every comparison would cost more than the algorithms
//    being compared.
//  * n together with the file size is a free integrity check -- a truncated or
//    interrupted write cannot look valid even before the hash is consulted.
//  * text_hash catches the worst failure mode of a cached baseline: silently
//    comparing against the suffix array of a text that has since changed.
//
// Canonical form: exactly n entries and no sentinel suffix, matching what
// libdivsufsort and libsais return.
struct SaHeader {
    uint32_t magic;
    uint16_t version;
    uint8_t index_bytes;
    uint8_t flags;
    uint64_t n;
    uint64_t sa_hash;
    uint64_t text_hash;
};
static_assert(sizeof(SaHeader) == 32, "SaHeader must be exactly 32 bytes");

constexpr uint32_t kSaMagic = 0x53494153u;  // 'S','A','I','S' read little-endian
constexpr uint16_t kSaVersion = 1;
constexpr size_t kSaHeaderBytes = sizeof(SaHeader);

// Writes sa[0..n) to `path`. The data goes to "<path>.part" and is renamed into
// place only once complete, so an interrupted run leaves nothing that looks
// loadable. `text_hash` should be hash_bytes() over the text that produced it.
// Throws std::runtime_error on any I/O failure.
void write_sa(const std::string& path, const Index* sa, size_t n, uint64_t text_hash);

// Zero-copy reader for a .sa32 file.
class MappedSa {
public:
    // Validates magic, version, index width, flags, and size-against-n; with
    // `verify_hash` also re-hashes the array. Throws std::runtime_error with a
    // specific message on any failure.
    static MappedSa open(const std::string& path, bool verify_hash = true);

    const Index* data() const { return data_; }
    size_t size() const { return static_cast<size_t>(header_.n); }
    const SaHeader& header() const { return header_; }
    Index operator[](size_t i) const { return data_[i]; }

    // Throws unless the file records `text_hash`, so a suffix array can never be
    // silently compared against the wrong text.
    void require_text_hash(uint64_t text_hash, const std::string& text_label) const;

private:
    MappedFile map_;
    SaHeader header_{};
    const Index* data_ = nullptr;
    std::string path_;
};

}  // namespace sac
