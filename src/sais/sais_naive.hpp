#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "common/sa_io.hpp"  // Index

namespace sac {

/*
    Builds the suffix array of text[0..n) by SA-IS, in canonical form:
    n entries without sentinel, matching brute froce, libsais, divsufsort.
    Sentinel is appended and handled internally within function.
    This is a textbook version of the SA-IS algorithm written for clarity rather
    than optimization. Optimizations attempted in sais_opt
    Notably, there is a separate uint8_T Type array that stores whether or not
    suffix i is S-type or not.
    Bucket arrays allocated and initialized at every induce pass and recursion level

    Throws std::invalid_argument if the text contains 0x00, which is reserved for
    the sentinel, and std::length_error if n does not fit a 32-bit index.
*/
std::vector<Index> build_sa_sais_naive(const uint8_t* text, size_t n);

}  // namespace sac
