#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "common/sa_io.hpp"  // Index

namespace sac {

/*
    Naive brute force suffix array construction algorithm.
    Uses std::sort with custom memcmp comparison lamabda for suffixes i and j
    O(nlogn) comparisons with each one taking O(n) => O(n^2 log n)
*/
std::vector<Index> build_sa_bruteforce(const uint8_t* text, size_t n);

}  // namespace sac
