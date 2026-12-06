#include "common/hash.hpp"

#include <cstring>

namespace sac {
namespace {

constexpr uint64_t kFnvPrime = 0x100000001b3ull;
constexpr uint64_t kFnvOffset = 0xcbf29ce484222325ull;

// splitmix64 finalizer: spreads the influence of the last word over all 64 bits,
// so a flipped bit near the end of the input cannot leave the hash unchanged in
// the bits we happen to print.
uint64_t avalanche(uint64_t x) {
    x ^= x >> 30;
    x *= 0xbf58476d1ce4e5b9ull;
    x ^= x >> 27;
    x *= 0x94d049bb133111ebull;
    x ^= x >> 31;
    return x;
}

}  // namespace

uint64_t hash_bytes(const void* data, size_t n) {
    const uint8_t* p = static_cast<const uint8_t*>(data);

    // Mixing the length in means a truncated input cannot hash like a short one.
    uint64_t h = kFnvOffset ^ (static_cast<uint64_t>(n) * kFnvPrime);

    size_t i = 0;
    for (; i + 8 <= n; i += 8) {
        uint64_t w;
        std::memcpy(&w, p + i, sizeof(w));  // no unaligned-load UB; one mov in practice
        h = (h ^ w) * kFnvPrime;
    }
    for (; i < n; ++i) {
        h = (h ^ p[i]) * kFnvPrime;
    }
    return avalanche(h);
}

}  // namespace sac
