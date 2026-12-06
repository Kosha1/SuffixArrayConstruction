#include "skew/skew_opt.hpp"

#include "common/sa_profile.hpp"

#include <algorithm>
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

//prefetch distance is the same as in SA-IS
constexpr size_t kPrefetchDistance = 48;

// Is the pair (a1, a2) lexicographically <= (b1, b2)?
bool leq(Index a1, Index a2, Index b1, Index b2) {
    return a1 < b1 || (a1 == b1 && a2 <= b2);
}

// Is the triple (a1, a2, a3) lexicographically <= (b1, b2, b3)?
bool leq(Index a1, Index a2, Index a3, Index b1, Index b2, Index b3) {
    return a1 < b1 || (a1 == b1 && leq(a2, a3, b2, b3));
}

// Exclusive prefix sum for buckets: denote starting sorted position for that character
void prefix_sum(Index* bucket, size_t sigma) {
    Index sum = 0;
    for (size_t c = 0; c <= sigma; ++c) {
        const Index n_c = bucket[c];
        bucket[c] = sum;
        sum += n_c;
    }
}

/*
    Scattering phase for radix sort. key[in[i]] (getting the character for the entry triple)
    is a random memory access that is prefetched.
*/
template <typename Char>
void radix_scatter(const Index* in, Index* out, const Char* key, size_t count, Index* bucket) {
    for (size_t i = 0; i < count; ++i) {
        if (i + kPrefetchDistance < count) {
            __builtin_prefetch(key + in[i + kPrefetchDistance]);
        }
        out[bucket[static_cast<size_t>(key[in[i]])]++] = in[i];
    }
}

/*
    Optimization: creation of the character histogram is done by iterating over type 12
    position characters in original text order, not in the previously sorted order of the input array
    like in the naive version. This reduces the number of random memory access.
*/
template <typename Char>
void count_sample(const Char* key, size_t limit, size_t sigma, Index* bucket) {
    std::fill(bucket, bucket + sigma + 1, 0);
    for (size_t p = 1; p < limit; p += 3) {
        ++bucket[static_cast<size_t>(key[p])];//mod 1 suffix char position
        if (p + 1 < limit) ++bucket[static_cast<size_t>(key[p + 1])]; //mod 2 suffix char position
    }
}

// The same in text order traversal for the mod-0 pass: positions are 0, 3, ..., 3(n0 - 1).
template <typename Char>
void count_mod0(const Char* key, size_t n0, size_t sigma, Index* bucket) {
    std::fill(bucket, bucket + sigma + 1, 0);
    for (size_t p = 0; p < 3 * n0; p += 3) ++bucket[static_cast<size_t>(key[p])];
}

/*
    Scattering phase of the mod-0 suffix radix sort. Mod-0 positions are fetched by
    the order of type1 suffixes in sa12, which already gives a sorted ordering based
    on the least significant key (A mod-0 suffix is a mod-0 char followed by a mod-1
    suffix
    The same prefetching optimization is used here as in the scatter_mod12
*/
template <typename Char>
void scatter_mod0(const Index* sa12, Index* out, const Char* key, size_t n02, size_t n0,
                  Index* bucket) {
    size_t placed = 0;
    for (size_t i = 0; i < n02; ++i) {
        if (i + kPrefetchDistance < n02) {
            const Index ahead = sa12[i + kPrefetchDistance];
            if (ahead < static_cast<Index>(n0)) __builtin_prefetch(key + ahead * 3);
        }
        const Index r = sa12[i];
        if (r < static_cast<Index>(n0)) {
            const Index p = r * 3;
            out[bucket[static_cast<size_t>(key[p])]++] = p;
            ++placed;
        }
    }
    
    assert(placed == n0);
    (void)placed;
}

/*
    Builds the suffix array of s[0..n), whose characters are in [1, sigma] and
    which must be readable (as 0) for kPad positions beyond n.
    sa must have room for n entries. Requires n >= 2 (otherwise no triples)
    Char is uint8_t at the top level and Index for the reduced strings of the recursion.
*/
template <typename Char>
void skew_core(const Char* s, Index* sa, size_t n, size_t sigma) {
    assert(n >= 2);

    // Positions split by type (mod 3 result).
    const size_t n0 = (n + 2) / 3;
    const size_t n1 = (n + 1) / 3;
    const size_t n2 = n / 3;
    const size_t n02 = n0 + n2;

    // One past the last sample position (for dummy position in mod3 == 1 case)
    const size_t limit = n + (n0 - n1);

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
        for (size_t i = 0; i < limit; ++i) {
            if (i % 3 != 0) sample[j++] = static_cast<Index>(i);
        }
        assert(j == n02);
    }

    /*
        Radix Sort type12 triples. The 3 passes share the same bucket/counter array
        Deallocated before the recursion call (alphabet size changes)
    */
    {
        std::vector<Index> bucket(sigma + 1);
        {
            SAC_PROF_SCOPE(kSkewTriple3);
            count_sample(s + 2, limit, sigma, bucket.data());
            prefix_sum(bucket.data(), sigma);
            radix_scatter(sample.data(), sa12.data(), s + 2, n02, bucket.data());
        }
        {
            SAC_PROF_SCOPE(kSkewTriple2);
            count_sample(s + 1, limit, sigma, bucket.data());
            prefix_sum(bucket.data(), sigma);
            radix_scatter(sa12.data(), sample.data(), s + 1, n02, bucket.data());
        }
        {
            SAC_PROF_SCOPE(kSkewTriple1);
            count_sample(s + 0, limit, sigma, bucket.data());
            prefix_sum(bucket.data(), sigma);
            radix_scatter(sample.data(), sa12.data(), s + 0, n02, bucket.data());
        }
    }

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
            //The same prefetching optimization as in scatter (triple chars are adjacent)
            if (i + kPrefetchDistance < n02) {
                __builtin_prefetch(s + sa12[i + kPrefetchDistance]);
            }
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
        optimization: a separate array of mod 0 positions is no longer created.
        The mod-0 positions (ordered by their adjacent mod 1 positions) are fetched on
        the fly in scatter_mod0()
    */
    std::vector<Index> sa0(n0, 0);
    {
        SAC_PROF_SCOPE(kSkewMod0Radix);
        std::vector<Index> bucket(sigma + 1);
        count_mod0(s, n0, sigma, bucket.data());
        prefix_sum(bucket.data(), sigma);
        scatter_mod0(sa12.data(), sa0.data(), s, n02, n0, bucket.data());
    }

    // Merge. A sample rank is turned back into a text position here; the dummy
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
            /*
                Optimization: prefetching in merge phase. Key comparsion requires both
                a character in text and ranks in inverse suffix array. Both are random
                memory accesses. The prefetch is done simultaneously for both the mod0
                sorted array and the mod12 sorted array
            */
            if (t + kPrefetchDistance < n02) {
                const Index r = sa12[t + kPrefetchDistance];
                if (r < static_cast<Index>(n0)) {
                    __builtin_prefetch(s + r * 3 + 1);
                    __builtin_prefetch(sample.data() + static_cast<size_t>(r) + n0);
                } else {
                    __builtin_prefetch(s + (r - static_cast<Index>(n0)) * 3 + 2);
                    __builtin_prefetch(sample.data() + static_cast<size_t>(r) - n0 + 1);
                }
            }
            if (p + kPrefetchDistance < n0) {
                const size_t q = static_cast<size_t>(sa0[p + kPrefetchDistance]);
                __builtin_prefetch(s + q);
                __builtin_prefetch(sample.data() + q / 3);
                __builtin_prefetch(sample.data() + q / 3 + n0);
            }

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

std::vector<Index> build_sa_skew_opt(const uint8_t* text, size_t n) {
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

    //Text padded in the original uint8_t form due to templating change of skew_core
    std::vector<uint8_t> t(n + kPad, 0);
    {
        SAC_PROF_SCOPE(kSkewTextCopy);
        std::copy(text, text + n, t.begin());
    }

    std::vector<Index> sa(n);
    skew_core(t.data(), sa.data(), n, 255);
    return sa;
}

}  // namespace sac
