#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace sac {

// Byte statistics for a text.
struct TextStats {
    std::array<uint64_t, 256> hist{};  // occurrences of each byte value
    uint64_t n = 0;                    // text length in bytes
    unsigned sigma = 0;                // number of distinct byte values
    int min_byte = -1;                 // smallest byte present, -1 if n == 0
    int max_byte = -1;                 // largest byte present, -1 if n == 0

    // SA-IS appends a sentinel that must compare smaller than every real
    // character. We use 0x00, so a text containing 0x00 cannot be fed in
    // directly -- it has to be remapped first.
    bool has_nul() const { return hist[0] != 0; }

    // True if any byte has the high bit set. Such texts only sort correctly
    // when every comparison is done on unsigned bytes.
    bool has_high_bytes() const;

    // Empirical order-0 entropy in bits per symbol.
    double entropy_bits() const;
};

// Single pass over data[0..n). O(n) time, O(1) extra space.
TextStats compute_stats(const uint8_t* data, size_t n);

}  // namespace sac
