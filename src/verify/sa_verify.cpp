#include "verify/sa_verify.hpp"

#include <algorithm>
#include <cstdio>
#include <vector>

namespace sac {
namespace {

// Also used as the rank of the empty suffix, which precedes every real suffix.
// Safe to overload because real ranks are non-negative.
constexpr Index kUnset = -1;

std::string dec(long long v) { return std::to_string(v); }

std::string hex2(uint8_t b) {
    char buf[8];
    std::snprintf(buf, sizeof(buf), "0x%02x", b);
    return buf;
}

VerifyResult bad(size_t position, std::string error) {
    VerifyResult r;
    r.ok = false;
    r.position = position;
    r.error = std::move(error);
    return r;
}

}  // namespace

VerifyResult verify_sa(const uint8_t* text, const Index* sa, size_t n, Index* isa) {
    // Pass 1: is sa a permutation of [0,n)?
    std::fill(isa, isa + n, kUnset);
    for (size_t i = 0; i < n; ++i) {
        const Index p = sa[i];
        if (p < 0 || static_cast<size_t>(p) >= n) {
            return bad(i, "SA[" + dec(static_cast<long long>(i)) + "] = " +
                              dec(static_cast<long long>(p)) + " is outside [0, " +
                              dec(static_cast<long long>(n)) + ")");
        }
        if (isa[p] != kUnset) {
            return bad(i, "SA[" + dec(isa[p]) + "] and SA[" + dec(static_cast<long long>(i)) +
                              "] are both " + dec(static_cast<long long>(p)) +
                              ", so SA is not a permutation");
        }
        isa[p] = static_cast<Index>(i);
    }

    // Pass 2: is every adjacent pair in lexicographic order?
    const auto out_of_order = [&](size_t i, size_t a, size_t b, const std::string& why) {
        return bad(i, "SA[" + dec(static_cast<long long>(i)) + "] = " +
                          dec(static_cast<long long>(a)) + " and SA[" +
                          dec(static_cast<long long>(i + 1)) + "] = " +
                          dec(static_cast<long long>(b)) + " are out of order: " + why);
    };

    for (size_t i = 0; i + 1 < n; ++i) {
        const size_t a = static_cast<size_t>(sa[i]);
        const size_t b = static_cast<size_t>(sa[i + 1]);
        const uint8_t ca = text[a];
        const uint8_t cb = text[b];

        if (ca != cb) {
            if (ca > cb) {
                return out_of_order(i, a, b,
                                    "first characters " + hex2(ca) + " > " + hex2(cb));
            }
            continue;
        }

        // Equal first characters, so the order of these two suffixes is the
        // order of the two that start one position later. An index of n is the
        // empty suffix.
        const Index ra = (a + 1 < n) ? isa[a + 1] : kUnset;
        const Index rb = (b + 1 < n) ? isa[b + 1] : kUnset;
        if (ra >= rb) {
            return out_of_order(i, a, b,
                                "first characters both " + hex2(ca) + " but rank(" +
                                    dec(static_cast<long long>(a + 1)) + ") = " + dec(ra) +
                                    " is not below rank(" +
                                    dec(static_cast<long long>(b + 1)) + ") = " + dec(rb));
        }
    }

    VerifyResult r;
    r.ok = true;
    return r;
}

VerifyResult verify_sa(const uint8_t* text, const Index* sa, size_t n) {
    std::vector<Index> isa(n);
    return verify_sa(text, sa, n, isa.data());
}

}  // namespace sac
