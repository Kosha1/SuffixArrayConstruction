#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "common/sa_io.hpp"  // Index

namespace sac {

/*
    Builds the suffix array of text[0..n) by SA-IS, in canonical form:
    n entries without sentinel, matching brute froce, libsais, divsufsort.
    This is a textbook version of the Skew algorithm written for clarity rather
    than optimization. Optimizations attempted in skew_opt

    NOTE: unlike sais-naive, skew-naive does not template the skew_core() function
    to accept both uint8_t chars and Index chars for the successive recursive passes
    Thus, the original text is first converted to int32_t (Index). This uses more memory.
    The skew-opt version changes skew_core() to accept templates

    Throws std::invalid_argument if the text contains 0x00, which the algorithm
    reserves as the padding value beyond the end of the string, and
    std::length_error if n does not fit a 32-bit index.    
*/
std::vector<Index> build_sa_skew_naive(const uint8_t* text, size_t n);

}  // namespace sac
