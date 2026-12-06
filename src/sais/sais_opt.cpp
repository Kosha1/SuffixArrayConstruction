#include "sais/sais_opt.hpp"

#include "common/sa_profile.hpp"

#include <algorithm>
#include <cassert>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <string>

namespace sac {
namespace {

constexpr Index kEmpty = -1;

/*
    Optimization: Because of the removed is_s type array, a separate l_counts is stored
    to determine the boundary of L suffixes and S suffixes within a bucket. This is used
    in the induce S pass to determine the type (through the limit variable)
 */
template <typename Char>
void count_chars_and_l_types(const Char* t, size_t m, size_t sigma, std::vector<Index>* counts,
                             std::vector<Index>* l_counts) {
    counts->assign(sigma, 0);
    l_counts->assign(sigma, 0);
    ++(*counts)[static_cast<size_t>(t[m - 1])];  // the sentinel: S-type, so no L count
    bool is_s = true;                            // the type of position i + 1
    for (size_t i = m - 1; i-- > 0;) {
        is_s = (t[i] < t[i + 1]) || (t[i] == t[i + 1] && is_s);
        const size_t c = static_cast<size_t>(t[i]);
        ++(*counts)[c];
        (*l_counts)[c] += static_cast<Index>(!is_s); //l_count accumulated branchlessly
    }
}

/*
    Visits every LMS position once through a backwards traversal.
    Suffix types for suffix to the right and current suffix determined on the fly
    Calls the Visit lambda function for LMS positions.
*/
template <typename Char, typename Visit>
void for_each_lms_descending(const Char* t, size_t m, Visit visit) {
    bool s_right = true;  // the sentinel at m - 1 is LMS
    for (size_t i = m - 1; i-- > 0;) { //pos 0 can never be LMS
        const bool s_here = (t[i] < t[i + 1]) || (t[i] == t[i + 1] && s_right);
        if (s_right && !s_here) visit(i + 1); //lambda function receives i+1 as argument p
        s_right = s_here;
    }
}

// First index of each character's bucket.
std::vector<Index> bucket_heads(const std::vector<Index>& counts) {
    SAC_PROF_SCOPE(kBucketArrays);
    std::vector<Index> heads(counts.size());
    Index sum = 0;
    for (size_t c = 0; c < counts.size(); ++c) {
        heads[c] = sum;
        sum += counts[c];
    }
    return heads;
}

// One past the last index of each character's bucket.
std::vector<Index> bucket_tails(const std::vector<Index>& counts) {
    SAC_PROF_SCOPE(kBucketArrays);
    std::vector<Index> tails(counts.size());
    Index sum = 0;
    for (size_t c = 0; c < counts.size(); ++c) {
        sum += counts[c];
        tails[c] = sum;
    }
    return tails;
}

// Optimization: software prefetch distance in the induce loops.
constexpr size_t kPrefetchDistance = 48;

// Clamp the lookahead position to a valid index lookahead position may be uninitialized (-1)
inline size_t lookahead_index(Index ahead) {
    return static_cast<size_t>(ahead > 0 ? ahead - 1 : 0);
}

/*
    Optimization: L pass does not need to check types in order to write to suffix array
    If suffix j-1 is S type, the write becomes spurious but does not affect correctness.
    In the L pass, correctly induced L-type suffixes and only be placed into the
    current or larger buckets in the suffix array. Spurious writes can only happen
    if suffix j is L-type and suffix j-1 is S-type. This forces t[j-1] < t[j] which
    means j-1 is placed into an earlier bucket and never reread and does not affect
    the placement of L suffixes

    S pass now uses the l_counts to calculate the boundary index between the L and S suffixes within a bucket.

    First Induce phase of algorithm needs to mark LMS suffixes (MSB bitwise NOT manipulation) for sorted LMS compaction.
    Second Induce phase is final step of algorithm: can not modify LMS values. Thus, MarkLMS bool template function used.
*/
template <bool MarkLms, typename Char>
void induce(const Char* t, Index* sa, size_t m, const std::vector<Index>& counts,
            const std::vector<Index>& l_counts) {
    {
        std::vector<Index> heads = bucket_heads(counts);
        SAC_PROF_SCOPE_PHASED(kInduce1L, kInduce2L);
        for (size_t i = 0; i < m; ++i) {
            if (i + kPrefetchDistance < m) {
                __builtin_prefetch(t + lookahead_index(sa[i + kPrefetchDistance]));
            }
            const Index j = sa[i];
            if (j > 0) {
                sa[heads[static_cast<size_t>(t[j - 1])]++] = j - 1;
            }
        }
    }
    {
        std::vector<Index> tails = bucket_tails(counts);
        SAC_PROF_SCOPE_PHASED(kInduce1S, kInduce2S);

        const auto place = [&](Index i, size_t limit) {
            if (static_cast<size_t>(i) >= kPrefetchDistance) {
                __builtin_prefetch(
                    t + lookahead_index(sa[static_cast<size_t>(i) - kPrefetchDistance]));
            }
            const Index j = sa[i];
            if (j > 0 && static_cast<size_t>(t[j - 1]) < limit) { //check on S type
                const Index p = j - 1;
                Index value = p;
                if constexpr (MarkLms) {
                    if (p > 0 && t[p - 1] > t[p]) value = ~p;
                }
                sa[--tails[static_cast<size_t>(t[p])]] = value;
            }
        };

        /*
            S pass: walk downwards along buckets, calculating boundaries on the fly  
        */
        Index end = static_cast<Index>(m);
        for (size_t c = counts.size(); c-- > 0;) {
            const Index start = end - counts[c];
            const Index split = start + l_counts[c];
            for (Index i = end; i-- > split;) place(i, c + 1); //S parition tests t[j-1] < c + 1
            for (Index i = split; i-- > start;) place(i, c); //L partition tests t[j-1] < c
            end = start;
        }
    }
}

/*
    Length of LMS substrings is now passed in and only character check is performed
*/
template <typename Char>
bool same_lms_substring(const Char* t, Index a, Index b, Index len) {
    for (Index k = 0; k < len; ++k) {
        if (t[a + k] != t[b + k]) return false;
    }
    return true;
}

// sais_core assumes t[m-1] is a sentinel: strictly smaller than every other
// character, and occurring exactly once. Char is uint8_t at the top level and
// Index for the reduced strings of the recursion.
template <typename Char>
void sais_core(const Char* t, Index* sa, size_t m, size_t sigma) {
    if (m == 1) {
        sa[0] = 0;
        return;
    }

    // One sweep, no type array: the character counts the bucket arrays need and
    // the L-type counts the S pass needs. The profiler's "char counts" row
    // reports no calls for this implementation, having been folded in here.
    std::vector<Index> counts;
    std::vector<Index> l_counts;
    {
        SAC_PROF_SCOPE(kClassify);
        count_chars_and_l_types(t, m, sigma, &counts, &l_counts);
    }

    // Stage 1: sort the LMS substrings. Seeding the buckets with LMS positions
    // in arbitrary (here, text) order is enough. Induced sort fixes their
    // relative order as a side effect.
    {
        SAC_PROF_SCOPE(kClears);
        std::fill(sa, sa + m, kEmpty);
    }
    {
        std::vector<Index> tails = bucket_tails(counts);
        SAC_PROF_SCOPE(kSeedLmsStage1);
        for_each_lms_descending(t, m, [&](size_t p) {
            sa[--tails[static_cast<size_t>(t[p])]] = static_cast<Index>(p);
        });
    }
    SAC_PROF_PHASE(1);
    induce<true>(t, sa, m, counts, l_counts);

    // Stage 2: the LMS substrings now sit in sorted order within sa. Compact
    // them to the front and give equal substrings equal names.
    // Induce S pass marked LMS suffixes through NOT: check sign and undo
    size_t n1 = 0;
    {
        SAC_PROF_SCOPE(kCompactLms);
        sa[n1++] = sa[0];//Sentinel is always LMS, does not have bitwise NOT applied
        for (size_t i = 1; i < m; ++i) {
            const Index v = sa[i];
            if (v < 0) sa[n1++] = ~v;
        }
    }
    /*
        LMS positions are at least two apart and the sentinel is the last one, so
        n1 never exceeds m/2. The reduced strings fit in the upper half of sa,
        disjoint from the reduced suffix array in the lower half.
    */
    assert(2 * n1 <= m);
    {
        SAC_PROF_SCOPE(kClears);
        std::fill(sa + n1, sa + m, kEmpty);
    }

    // Without type array, need to compute lengths of LMS substrings on the fly by iterating
    // all positions
    {
        SAC_PROF_SCOPE(kLmsLengths);
        size_t next = m;  // the LMS position to the right, m meaning "none yet"
        for_each_lms_descending(t, m, [&](size_t p) {
            // The sentinel's substring is itself: length 1
            // every other is the distance to the next LMS position.
            sa[n1 + p / 2] = static_cast<Index>(next == m ? 1 : next - p);
            next = p;
        });
    }

    size_t names = 0;
    Index prev = kEmpty;
    Index prev_len = 0;
    {
    SAC_PROF_SCOPE(kNaming);
    for (size_t i = 0; i < n1; ++i) {
        const Index pos = sa[i];
        // Two LMS positions differ by at least 2, so pos/2 is a distinct slot.
        // Read the length out before the name goes in on top of it, and keep the
        // previous one in a register for the same reason.
        const size_t slot = n1 + static_cast<size_t>(pos) / 2;
        const Index len = sa[slot];
        if (prev == kEmpty || len != prev_len || !same_lms_substring(t, prev, pos, len)) {
            ++names;
            prev = pos;
            prev_len = len;
        }
        sa[slot] = static_cast<Index>(names - 1);
    }
    }
    // Squeeze the names into the top n1 slots: that is the reduced string.
    {
        SAC_PROF_SCOPE(kSqueezeNames);
        for (size_t i = m, j = m; i-- > n1;) {
            if (sa[i] != kEmpty) sa[--j] = sa[i];
        }
    }

    Index* sa1 = sa;
    const Index* t1 = sa + (m - n1);

    if (names < n1) {
        // Some LMS substrings are equal, so their suffixes are not yet ordered.
        // Recurse on the reduced string, whose sentinel is the name of the
        // sentinel's own LMS substring: always 0, always last.
        sais_core(t1, sa1, n1, names);
    } else {
        // All names distinct: the reduced suffix array is just the inverse.
        SAC_PROF_SCOPE(kDirectInverse);
        for (size_t i = 0; i < n1; ++i) {
            sa1[static_cast<size_t>(t1[i])] = static_cast<Index>(i);
        }
    }

    /*
        Stage 3: translate reduced positions back to text positions, re-seed the
        buckets with the LMS suffixes now in their true order, and induce again.
        Opitimization: remove the separate lms array and reuse the suffix array
        scratch space. Use descending LMS sweep to first record positions and then
        translate into original text positions
    */
    {
        SAC_PROF_SCOPE(kLmsMapBack);
        Index* lms = sa + n1;
        size_t k = n1;
        for_each_lms_descending(t, m, [&](size_t p) { lms[--k] = static_cast<Index>(p); });
        assert(k == 0);  // the sweep must find exactly the n1 that compaction did
        for (size_t i = 0; i < n1; ++i) sa1[i] = lms[static_cast<size_t>(sa1[i])];
    }

    {
        SAC_PROF_SCOPE(kClears);
        std::fill(sa + n1, sa + m, kEmpty);
    }
    {
        std::vector<Index> tails = bucket_tails(counts);
        SAC_PROF_SCOPE(kSeedLmsStage3);
        // Backwards, so that a slot is cleared before anything can be written
        // over it: the i-th smallest LMS suffix always lands at an index >= i.
        for (size_t i = n1; i-- > 0;) {
            const Index pos = sa[i];
            sa[i] = kEmpty;
            sa[--tails[static_cast<size_t>(t[pos])]] = pos;
        }
    }
    SAC_PROF_PHASE(2);
    induce<false>(t, sa, m, counts, l_counts);
}

}  // namespace

std::vector<Index> build_sa_sais_opt(const uint8_t* text, size_t n) {
    if (n + 1 > static_cast<size_t>(std::numeric_limits<Index>::max())) {
        throw std::length_error("sais: " + std::to_string(n) +
                                " bytes exceeds what a 32-bit index can address");
    }
    if (n != 0 && std::memchr(text, 0, n) != nullptr) {
        throw std::invalid_argument(
            "sais: the text contains 0x00, which is reserved for the sentinel "
            "(text_stats --require-nul-free rejects such a text)");
    }

    // The sentinel needs a writable buffer. Reading the zero padding past the
    // end of a file mapping would avoid the copy, but only when the file size
    // is not a page multiple -- and every corpus file here is an exact multiple
    // of 2^20, so text[n] would be one byte past the mapping and take a SIGBUS.
    const size_t m = n + 1;
    std::vector<uint8_t> t(m);
    {
        SAC_PROF_SCOPE(kTextCopy);
        std::copy(text, text + n, t.begin());
        t[n] = 0;
    }

    std::vector<Index> sa(m);
    sais_core(t.data(), sa.data(), m, 256);

    // Sentinel is always first in SA: santiy check
    if (sa[0] != static_cast<Index>(n)) {
        throw std::logic_error("sais: internal error -- the sentinel suffix is at index " +
                               std::to_string(sa[0]) + ", expected " + std::to_string(n));
    }
    {
        SAC_PROF_SCOPE(kStripSentinel);
        sa.erase(sa.begin());  // in place, so the peak stays at one array
    }
    return sa;
}

}  // namespace sac
