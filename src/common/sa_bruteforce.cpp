#include "common/sa_bruteforce.hpp"

#include <algorithm>
#include <cstring>

namespace sac {

std::vector<Index> build_sa_bruteforce(const uint8_t* text, size_t n) {
    std::vector<Index> sa(n);
    for (size_t i = 0; i < n; ++i) sa[i] = static_cast<Index>(i);

    std::sort(sa.begin(), sa.end(), [text, n](Index a, Index b) {
        const size_t la = n - static_cast<size_t>(a);
        const size_t lb = n - static_cast<size_t>(b);
        // memcmp compares as unsigned bytes
        const int c = std::memcmp(text + a, text + b, std::min(la, lb));
        if (c != 0) return c < 0;
        // One suffix is a proper prefix of the other; the shorter sorts first.
        return la < lb;
    });

    return sa;
}

}  // namespace sac
