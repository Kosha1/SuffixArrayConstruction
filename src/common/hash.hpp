#pragma once

#include <cstddef>
#include <cstdint>

namespace sac {

// 64-bit non-cryptographic hash (FNV-1a over 8-byte words, then avalanched).
//
// Used for two jobs: detecting a corrupt or truncated suffix array file, and
// detecting that a suffix array has been paired with a text it was not built
// from. No collision resistance needed: simple one multiply per 8 bytes, several GB/s.
uint64_t hash_bytes(const void* data, size_t n);

}  // namespace sac
