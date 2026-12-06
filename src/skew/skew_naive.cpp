#include "skew/skew_naive.hpp"

#include "common/sa_profile.hpp"

#include <cassert>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <string>

namespace sac {
namespace {

/*
    Pad text by three positions (with 0) to ensure all triple reads are valid.
    This includes the n mod 3 == 1 case (0120) where an extra dummy position is
    added at position n (to ensure all mod 0 positions can be correctly sorted)
*/
constexpr size_t kPad = 3;

// Is the pair (a1, a2) lexicographically <= (b1, b2)?
bool leq(Index a1, Index a2, Index b1, Index b2) {
    return a1 < b1 || (a1 == b1 && a2 <= b2);
}

// Is the triple (a1, a2, a3) lexicographically <= (b1, b2, b3)?
bool leq(Index a1, Index a2, Index a3, Index b1, Index b2, Index b3) {
    return a1 < b1 || (a1 == b1 && leq(a2, a3, b2, b3));
}


/*
    Single pass of a radix sort. Reads the positions in "in" and writes
    the sorted ones to "out" ordered by the key[position]
*/
void radix_pass(const Index* in, Index* out, const Index* key, size_t count, size_t sigma) {
    std::vector<Index> bucket(sigma + 1, 0);
    for (size_t i = 0; i < count; ++i) ++bucket[static_cast<size_t>(key[in[i]])]; // character bucket lengths
    // Exclusive prefix sum: bucket[c] becomes the output index c starts at.
    Index sum = 0;
    for (size_t c = 0; c <= sigma; ++c) {
        const Index n_c = bucket[c];
        bucket[c] = sum;
        sum += n_c;
    }
    for (size_t i = 0; i < count; ++i) {
        out[bucket[static_cast<size_t>(key[in[i]])]++] = in[i];
    }
}

/*
    Builds the suffix array of s[0..n), whose characters are in [1, sigma] and
    which must be readable (as 0) for kPad positions beyond n.
    sa must have room for n entries. Requires n >= 2 (otherwise no triples)
*/
void skew_core(const Index* s, Index* sa, size_t n, size_t sigma) {
    assert(n >= 2);

    // Positions split by type (mod 3 result).
    const size_t n0 = (n + 2) / 3; // number of n mod 3 == 0 positions
    const size_t n1 = (n + 1) / 3; // number of n mod 3 == 1 positions
    const size_t n2 = n / 3; // number of n mod 3 == 2 positions

    /*
        n02 used instead of n12 due to n mod 3 == 1 case (0120) having 1 more type 0 suffix
        than type 1 suffix. Extra padding position is used to make "n0 == n1" for merge step
    */
    const size_t n02 = n0 + n2;

    std::vector<Index> sample(n02 + kPad, 0); //positions of type 1 and type 2 suffixes
    std::vector<Index> sa12(n02 + kPad, 0);

    /*
        Fill in sample array with type 1 and type 2 positions
        The upper limit is n + (n0 - n1): mod 3 == 1 adds extra dummy position
        Without it n0 could exceed the number of mod-1 sample positions and the
        mod-0 suffixes would have nothing to be compared against in the merge.
        The dummy's triple is (0, 0, 0), so it sorts first and the merge simply skips it.
    */
    {
        SAC_PROF_SCOPE(kSkewSample);
        size_t j = 0;
        for (size_t i = 0; i < n + (n0 - n1); ++i) {
            if (i % 3 != 0) sample[j++] = static_cast<Index>(i);
        }
        assert(j == n02);
    }

    // Sort the sample by its triples: least significant character first.
    { SAC_PROF_SCOPE(kSkewTriple3); radix_pass(sample.data(), sa12.data(), s + 2, n02, sigma); }
    { SAC_PROF_SCOPE(kSkewTriple2); radix_pass(sa12.data(), sample.data(), s + 1, n02, sigma); }
    { SAC_PROF_SCOPE(kSkewTriple1); radix_pass(sample.data(), sa12.data(), s + 0, n02, sigma); }

    /*
        Assign names to the sorted triples. Start from 1 (0 reserved for padding chars)
        Equal triples receive equal names (single linear pass since everything is sorted)

        Afterwards, assign type-1 suffixes into lower half of sample and type-2 suffixes into
        upper half. This forms the concatenated type 12 reduced string stored in sample
    */
    size_t names = 0;
    {
        SAC_PROF_SCOPE(kSkewNaming);
        Index c0 = -1, c1 = -1, c2 = -1;
        for (size_t i = 0; i < n02; ++i) {
            const size_t p = static_cast<size_t>(sa12[i]);
            if (s[p] != c0 || s[p + 1] != c1 || s[p + 2] != c2) {
                ++names;
                c0 = s[p];
                c1 = s[p + 1];
                c2 = s[p + 2];
            }
            if (p % 3 == 1) {
                sample[p / 3] = static_cast<Index>(names);  // lower half
            } else {
                sample[p / 3 + n0] = static_cast<Index>(names);  // upper half
            }
        }
    }

    if (names < n02) {
        // Two triples were equal, so the sample order is not yet decided.
        // Recurse on the reduced string of names (in sample)
        skew_core(sample.data(), sa12.data(), n02, names);
        // Invert, so sample[] holds each sample suffix's rank (1-based) i.e. inverse suffix array
        SAC_PROF_SCOPE(kSkewRanks);
        for (size_t i = 0; i < n02; ++i) {
            sample[static_cast<size_t>(sa12[i])] = static_cast<Index>(i + 1);
        }
    } else {
        // Every triple was distinct, so the names already are the order.
        SAC_PROF_SCOPE(kSkewRanks);
        for (size_t i = 0; i < n02; ++i) {
            sa12[static_cast<size_t>(sample[i]) - 1] = static_cast<Index>(i);
        }
    }

    /*
        Sort the mod-0 suffixes. Suffix 3i is one character followed by suffix
        3i+1, which is a mod-1 sample suffix whose rank is now known: 2 radix passes
    */
    std::vector<Index> sample0(n0, 0);
    std::vector<Index> sa0(n0, 0);
    // Equivalent to the first radix pass on the mod-1 suffix ranks (sa12[i] < n0 selects mod-1 suffixes)
    {
        SAC_PROF_SCOPE(kSkewMod0Collect);
        size_t j = 0;
        for (size_t i = 0; i < n02; ++i) {
            if (sa12[i] < static_cast<Index>(n0)) sample0[j++] = 3 * sa12[i];
        }
        assert(j == n0);
    }
    //second radix pass for sorting mod 0 suffixes
    { SAC_PROF_SCOPE(kSkewMod0Radix); radix_pass(sample0.data(), sa0.data(), s, n0, sigma); }

    // Merge. A sample rank is turned back into a text position. The dummy
    // sample position, when there is one, sits at sa12[0] and is skipped by
    // starting t at n0 - n1.
    const auto sample_pos = [&](size_t t) -> Index {
        const Index r = sa12[t];
        return r < static_cast<Index>(n0) ? r * 3 + 1
                                          : (r - static_cast<Index>(n0)) * 3 + 2;
    };

    {
        SAC_PROF_SCOPE(kSkewMerge);
        size_t p = 0;              // into sa0, the mod-0 suffixes
        size_t t = n0 - n1;        // into sa12, the sample suffixes
        for (size_t k = 0; k < n; ++k) {
            const Index i = sample_pos(t);      // current sample suffix
            const Index j = sa0[p];             // current mod-0 suffix
            // Merge phase: either 2-key or 3-key comparisons depending on if entry in sample is mod 1 or mod 2
            const bool sample_first =
                sa12[t] < static_cast<Index>(n0)
                    ? leq(s[i], sample[static_cast<size_t>(sa12[t]) + n0],  //
                          s[j], sample[static_cast<size_t>(j) / 3])
                    : leq(s[i], s[i + 1],
                          sample[static_cast<size_t>(sa12[t]) - n0 + 1],  //
                          s[j], s[j + 1], sample[static_cast<size_t>(j) / 3 + n0]);

            if (sample_first) {
                sa[k] = i;
                ++t;
                if (t == n02) {  // sample exhausted: the rest is mod-0, in order
                    for (++k; p < n0; ++p, ++k) sa[k] = sa0[p];
                }
            } else {
                sa[k] = j;
                ++p;
                if (p == n0) {  // mod-0 exhausted: the rest is sample, in order
                    for (++k; t < n02; ++t, ++k) sa[k] = sample_pos(t);
                }
            }
        }
    }
}

}  // namespace

std::vector<Index> build_sa_skew_naive(const uint8_t* text, size_t n) {
    if (n + kPad > static_cast<size_t>(std::numeric_limits<Index>::max())) {
        throw std::length_error("skew: " + std::to_string(n) +
                                " bytes exceeds what a 32-bit index can address");
    }
    if (n != 0 && std::memchr(text, 0, n) != nullptr) {
        throw std::invalid_argument(
            "skew: the text contains 0x00, which is reserved as the padding "
            "value past the end of the string "
            "(text_stats --require-nul-free rejects such a text)");
    }

    // n < 2 has no sample suffixes to merge against, so skew_core does not
    // apply. Both answers are immediate.
    if (n == 0) return {};
    if (n == 1) return {0};

    // Creates 32-bit version of the text, matching the successive recursive calls
    // Padding to ensure triples exist at the end
    std::vector<Index> s(n + kPad, 0);
    {
        SAC_PROF_SCOPE(kSkewTextCopy);
        for (size_t i = 0; i < n; ++i) s[i] = text[i];
    }

    std::vector<Index> sa(n);
    skew_core(s.data(), sa.data(), n, 255);
    return sa;
}

}  // namespace sac
