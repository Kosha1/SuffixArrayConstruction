#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "common/sa_io.hpp"  // Index

namespace sac {

/*
    Implementation of Skew with some optimizations compared to naive reeference.
    Profiling naive version (sa_build --algo=skew-naive --profile), puts the most of
    runtime in the four radix passes (47%), merge phase (31%) and type 12 naming (12%)

    Changes:
    1.  Made skew_core templated to receive both the original uint8_t text for the top level
        call and Index for the renamed type12 triples recursive subcalls. This change makes
        the implementation more in line with the SA-IS implementation
    2.  Software prefetching using __builtin_prefetch in radix, naming, and merge steps
    3.  Radix sort changed to reuse same bucket array for all 3 radix passes rather than allocating
        new one in intial type 12 sorting. The naive version of radix sort constructed the character
        histogram and buckets by iterating in order of the previous sorted radix pass. This introduces
        random memory access. The radix sort changed to construct histograms in text position order.
        The results of this are separate functions for counting chars and scattering them as well as 
        different function for the type 12 radix sort and type 0 radix sort.
        For sorting mod0 suffixes with radix sort, an intermediate array of mod 0 positions is not needed
        since the sa12 array already can gives the mod 0 positions sorted by their adjacent mod 1 suffixes
        (essentially the first of two pass of radix sort for mod 0 suffixes was computed through sa12

    Throws std::invalid_argument if the text contains 0x00, which the algorithm
    reserves as the padding value beyond the end of the string, and
    std::length_error if n does not fit a 32-bit index.
*/
std::vector<Index> build_sa_skew_opt(const uint8_t* text, size_t n);

}  // namespace sac
