#include "common/alphabet.hpp"

#include <cmath>

namespace sac {

bool TextStats::has_high_bytes() const {
    for (unsigned b = 0x80; b < 256; ++b) {
        if (hist[b] != 0) return true;
    }
    return false;
}

double TextStats::entropy_bits() const {
    if (n == 0) return 0.0;
    double h = 0.0;
    for (uint64_t c : hist) {
        if (c == 0) continue;
        const double p = static_cast<double>(c) / static_cast<double>(n);
        h -= p * std::log2(p);
    }
    return h;
}

TextStats compute_stats(const uint8_t* data, size_t n) {
    TextStats s;
    s.n = n;

    for (size_t i = 0; i < n; ++i) ++s.hist[data[i]];

    for (unsigned b = 0; b < 256; ++b) {
        if (s.hist[b] != 0) {
            ++s.sigma;
            if (s.min_byte < 0) s.min_byte = static_cast<int>(b);
            s.max_byte = static_cast<int>(b);
        }
    }
    return s;
}

}  // namespace sac
