#include "sais/sais_naive.hpp"

#include "common/sa_profile.hpp"

#include <algorithm>
#include <cassert>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <string>

namespace sac {
namespace {

constexpr Index kEmpty = -1;//Uniinitialized position in suffix array

// 1 = S-type, 0 = L-type. One byte per position
using Types = std::vector<uint8_t>;

//template <typename Char> is used since top layer has characters as uint8_t
//while successive recursion layers assign Index (integer) names to LMS suffixes

// A position is S-type if its suffix is smaller than the suffix one to its
// right, L-type otherwise. The sentinel is S-type by definition, and the rule
// then propagates right to left in one pass.
template <typename Char>
Types classify(const Char* t, size_t m) {
    Types is_s(m, 0);
    is_s[m - 1] = 1;
    for (size_t i = m - 1; i-- > 0;) {
        is_s[i] = (t[i] < t[i + 1]) || (t[i] == t[i + 1] && is_s[i + 1] != 0);
    }
    return is_s;
}

// Leftmost S-type: an S-type position whose left neighbour is L-type. Position 0
// does not qualify, negative index means "empty slot".
inline bool is_lms(const Types& is_s, Index i) {
    if (i <= 0) return false;
    const size_t p = static_cast<size_t>(i);
    return is_s[p] != 0 && is_s[p - 1] == 0;
}

// Frequency information for each character to determine char bucket starts and ends
template <typename Char>
std::vector<Index> char_counts(const Char* t, size_t m, size_t sigma) {
    std::vector<Index> counts(sigma, 0);
    for (size_t i = 0; i < m; ++i) ++counts[static_cast<size_t>(t[i])];
    return counts;
}

//Characters not present in text still get assigned bucket head/tail but they are overwritten by later chars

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

/*
    The heart of the algorithm. Given some correctly placed suffixes in sa, derive
    every other suffix from them in two linear scans.

    The L pass goes left to right: when suffix j is known to sit at sa[i], the
    suffix starting one character earlier is determined if that character is
    L-type, because an L-type suffix is larger than its right neighbour and so
    belongs at the current front of its bucket. Reading sa in increasing order
    means every suffix is read only after it has been placed.

    The S pass then goes right to left for the mirror-image reason, filling
    S-type suffixes from the back of their buckets.
*/
template <typename Char>
void induce(const Char* t, Index* sa, size_t m, const Types& is_s,
            const std::vector<Index>& counts) {
    {
        std::vector<Index> heads = bucket_heads(counts);
        SAC_PROF_SCOPE_PHASED(kInduce1L, kInduce2L);
        for (size_t i = 0; i < m; ++i) {
            const Index j = sa[i];
            if (j > 0 && is_s[static_cast<size_t>(j) - 1] == 0) {
                sa[heads[static_cast<size_t>(t[j - 1])]++] = j - 1;
            }
        }
    }
    {
        std::vector<Index> tails = bucket_tails(counts);
        SAC_PROF_SCOPE_PHASED(kInduce1S, kInduce2S);
        for (size_t i = m; i-- > 0;) {
            const Index j = sa[i];
            if (j > 0 && is_s[static_cast<size_t>(j) - 1] != 0) {
                sa[--tails[static_cast<size_t>(t[j - 1])]] = j - 1;
            }
        }
    }
}

/*
    The last and first character of adjacent LMS strings technically overlap.
    However, when comparing lms strings, this function excludes the terminating
    LMS character when determining equality. The final output is correct either
    way due to the overlap
*/
template <typename Char>
bool lms_substrings_share_name(const Char* t, const Types& is_s, size_t m, Index a, Index b) {
    /*
        The sentinel's LMS substring has length 1 and is unique, so it is never
        equal to another. Handling it here also means the loop below cannot run
        off the end: every other LMS substring is terminated by a later LMS
        position, and the sentinel is always one.
    */
    const Index last = static_cast<Index>(m) - 1;
    if (a == last || b == last) return false;

    for (Index k = 0;; ++k) {
        const bool a_end = is_lms(is_s, a + k);
        const bool b_end = is_lms(is_s, b + k);
        // Same length. The terminator itself is the next substring's business.
        if (k > 0 && a_end && b_end) return true;
        if (a_end != b_end) return false;  // one ended first
        if (t[a + k] != t[b + k]) return false;
    }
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

    //Assign all suffix positions an S or L-type in a separate array
    Types is_s;
    {
        SAC_PROF_SCOPE(kClassify);
        is_s = classify(t, m);
    }
    //Determine character frequencies: used when determining bucket heads/tails
    std::vector<Index> counts;
    {
        SAC_PROF_SCOPE(kCharCounts);
        counts = char_counts(t, m, sigma);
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
        for (size_t i = 1; i < m; ++i) { // i = 0 can never be an LMS suffix
            if (is_lms(is_s, static_cast<Index>(i))) {
                sa[--tails[static_cast<size_t>(t[i])]] = static_cast<Index>(i);
            }
        }
    }
    SAC_PROF_PHASE(1);
    induce(t, sa, m, is_s, counts);

    // Stage 2: the LMS substrings now sit in sorted order within sa. Compact
    // them to the front and give equal substrings equal names.
    size_t n1 = 0; // number of LMS suffixes
    {
        SAC_PROF_SCOPE(kCompactLms);
        for (size_t i = 0; i < m; ++i) {
            if (is_lms(is_s, sa[i])) sa[n1++] = sa[i];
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

    size_t names = 0;
    Index prev = kEmpty;
    {
    SAC_PROF_SCOPE(kNaming);
    for (size_t i = 0; i < n1; ++i) {
        const Index pos = sa[i];
        if (prev == kEmpty || !lms_substrings_share_name(t, is_s, m, prev, pos)) {
            ++names;
            prev = pos;
        }
        // Two LMS positions differ by at least 2, so pos/2 is a distinct slot.
        sa[n1 + static_cast<size_t>(pos) / 2] = static_cast<Index>(names - 1);
    }
    }
    // Squeeze the names into the top n1 slots: that is the reduced string.
    {
        SAC_PROF_SCOPE(kSqueezeNames);
        for (size_t i = m, j = m; i-- > n1;) {
            if (sa[i] != kEmpty) sa[--j] = sa[i];
        }
    }

    //New reduced text and suffix array pointers
    Index* sa1 = sa;
    const Index* t1 = sa + (m - n1);

    if (names < n1) {
        // Some LMS substrings are equal, so their suffixes are not yet ordered.
        // Recurse on the reduced string, whose sentinel is the name of the
        // sentinel's own LMS substring: always 0, always last.
        sais_core(t1, sa1, n1, names);
    } else {
        // All names distinct: the reduced suffix array is just the inverse t1 array
        // Start of Stage 2 populated sa[0..n1-1] with indices mapping to the original text t, not the reduced t1
        // Technically, this else block can be removed and the kLmsMapBack can be move to the name < n1 block
        // kLMSMapBack undoes this operation and restores what the start of stage 2 did with the suffix array
        // This change does not affect runtime.
        SAC_PROF_SCOPE(kDirectInverse);
        for (size_t i = 0; i < n1; ++i) {
            sa1[static_cast<size_t>(t1[i])] = static_cast<Index>(i);
        }
    }

    // Stage 3: translate reduced positions back to text positions, re-seed the
    // buckets with the LMS suffixes now in their true order, and induce again.
    {
        SAC_PROF_SCOPE(kLmsMapBack);
        std::vector<Index> lms;
        lms.reserve(n1);
        for (size_t i = 1; i < m; ++i) {
            if (is_lms(is_s, static_cast<Index>(i))) lms.push_back(static_cast<Index>(i));
        }
        assert(lms.size() == n1);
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
    induce(t, sa, m, is_s, counts);
}

}  // namespace

std::vector<Index> build_sa_sais_naive(const uint8_t* text, size_t n) {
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
