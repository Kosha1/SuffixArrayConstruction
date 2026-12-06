#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "common/sa_io.hpp"  // Index

namespace sac {

/*
    Wrapper over the two reference suffix array libraries (libdivsufsort and libsais)
    for benchmarking
    Both are built single-threaded without OpenMP (see external/CMakeLists.txt)

    Both libraries use a 32-bit interface for suffixes, the same width as sac::Index
    Both return the canonical form suffix arrays: n characters, n entries, no sentinel suffix
    This project's implementations use sentinels internally but return this canonical form

    Each throws std::runtime_error if the input is too large for a 32-bit index or
    if the library returns a failure.
*/

// libdivsufsort, the two-stage induced-sort algorithm
std::vector<Index> build_sa_divsufsort(const uint8_t* text, size_t n);

// libsais: state of the art optimized SA-IS algorithm
std::vector<Index> build_sa_libsais(const uint8_t* text, size_t n);

}  // namespace sac
