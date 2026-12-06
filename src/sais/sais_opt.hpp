#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "common/sa_io.hpp"  // Index

namespace sac {

/*
    Implementation of SA-IS with some optimizations compared to naive reference.
    Profiling naive version (sa_build --algo=sais-naive --profile) shows 57% of runtime
    is in the 4 induce passes (2 passes per induce phase at start and at end)

    The core two optimizations are software prefetching in the induce loops and removal of 
    separate is_s array. Cache misses from random memory access is the core bottleneck of the
    algorithm.

    __builtin_prefetch(t + lookahead_index(sa[i + kPrefetchDistance]));
    Prefetch distance was tested over 8, 16, 24, 32, 48, 64 and 96.
    Distance of >= 24 gives the same results. 48 was chosen

    Removal of the separate is_s array. This further eliminates random access memory
    compared to naive version and reduced memory allocations. Removal of the array
    requires several modifications to the algorithm:

    1.  The L pass of the induce phase no longer checks whether the j-1 suffix is L type.
        This introduces "spurious" writes that do not affect future suffixes or correctness
    2.  The S pass of the induce phase no longer checks whether the j-1 suffix is S type.
        Checking can be done on the fly since within buckets, all L type suffixes come before
        S type suffixes. The "limit" positions within each bucket are computed at the start of the
        algorithm when char counts are computed.
    3.  During LMS seeding, LMS type can be determined on the fly in a backwards pass of the text
    4.  Subproblem requires compaction of the sorted LMS suffixes for naming. You can not determine
        the LMS types on the fly here (due to the sorted order). Thus, the S pass in the first induce 
        phase stores LMS information in the most significant bit (signed int32 Index, msb determines sign)
        LMS suffixes were stored as ~p (bitwise not). During LMS compaction, check whether or not the value
        is less than 0. If yes, then suffix is LMS and reverse the bitwise not.

    On english.200MB sais-opt achieves a 1.73x speedup against sais-naive
*/

// Throws std::invalid_argument if the text contains 0x00, which is reserved for
// the sentinel, and std::length_error if n does not fit a 32-bit index.
std::vector<Index> build_sa_sais_opt(const uint8_t* text, size_t n);

}  // namespace sac
