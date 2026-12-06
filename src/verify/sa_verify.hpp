#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "common/sa_io.hpp"  // Index

namespace sac {

struct VerifyResult {
    bool ok = false;
    std::string error;    // empty if and only if ok
    size_t position = 0;  // index into SA where the problem was found

    explicit operator bool() const { return ok; }
};

/*
    Independent Verifier that sa[0..n) is the true suffix array of text[0..n).
    Text does not need to have a sentinel suffix.

    This verifier algorithm is not dependent on any reference suffix array construction implementation.
    The algorithm runs in two linear passes (O(n) time) and required 4n bytes of scratch space.

    First Pass: Check that suffix array is valid permutation of [0,..,n-1]
        Done by constructing an inverse suffix array (ensuring no repeats or out of bounds indices)
        
    Second Pass: Check lexicographic order of entries in the suffix array.
        For each pair of adjacent lexicographic suffixes a=SA[i] and b=SA[i+1]:
            verify that text[a] < text[b] OR
            if text[a] == text[b], verify that ISA[a+1] < ISA[b+1] (ISA[n] = -1 edge case)

    The above argument is correct by induction.

    NOTE: ISA[SA[i]] = i is a random memory access: cache misses will slow down performance
    Code is not optimized to prefetch future memory addresses into caches.
    Thus, this verifier takes slightly longer to run than libsais as a whole
*/

VerifyResult verify_sa(const uint8_t* text, const Index* sa, size_t n);

//Overloaded function that does not new allocate array for ISA, uses space provided by isa_scratch argument
VerifyResult verify_sa(const uint8_t* text, const Index* sa, size_t n, Index* isa_scratch);

}  // namespace sac
