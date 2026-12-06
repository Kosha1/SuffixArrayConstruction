/*
    Tests the suffix array verifier algorithm over an exhaustive set of short length strings.

    The suffix array of a text is unique, so a correct verifier must accept
    exactly one of the n! permutations of [0,n) and reject every other. That is a
    complete characterisation, and for small n it can be checked by brute force
    enumeration

    Three types of input text strings:
    1.  Exhaustive: all strings over small alphabets, all permutations.
    2.  Structured: the shapes induced sorting is fragile about (runs of one
        character, strict periodicity, Fibonacci and Thue-Morse words), with
        every single-swap perturbation rejected.
    3.  Random: longer strings over several alphabet sizes, with perturbations.
*/

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <numeric>
#include <random>
#include <string>
#include <vector>

#include "common/sa_bruteforce.hpp"
#include "verify/sa_verify.hpp"

namespace {

int failures = 0;
int checks = 0;

void fail(const std::string& what) {
    if (failures < 10) std::printf("  FAIL  %s\n", what.c_str());
    ++failures;
}

std::string show(const std::vector<uint8_t>& s) {
    return std::string(reinterpret_cast<const char*>(s.data()), s.size());
}

std::string show(const std::vector<sac::Index>& v) {
    std::string out = "[";
    for (size_t i = 0; i < v.size(); ++i) {
        if (i) out += ",";
        out += std::to_string(v[i]);
    }
    return out + "]";
}

// Type 1: for one string, assert the verifier accepts exactly the true suffix
// array out of all n! permutations.
void check_all_permutations(const std::vector<uint8_t>& s) {
    const size_t n = s.size();
    const std::vector<sac::Index> expected = sac::build_sa_bruteforce(s.data(), n);

    std::vector<sac::Index> perm(n);
    std::iota(perm.begin(), perm.end(), 0);

    size_t accepted = 0;
    do {
        const sac::VerifyResult r = sac::verify_sa(s.data(), perm.data(), n);
        ++checks;
        if (r.ok) {
            ++accepted;
            if (perm != expected) {
                fail("accepted a non-suffix-array for '" + show(s) + "': " + show(perm) +
                     " (true SA is " + show(expected) + ")");
            }
        } else if (perm == expected) {
            fail("rejected the true suffix array for '" + show(s) + "': " + r.error);
        }
    } while (std::next_permutation(perm.begin(), perm.end()));

    if (accepted != 1) {
        fail("accepted " + std::to_string(accepted) + " permutations for '" + show(s) +
             "', expected exactly 1");
    }
}

template <typename F>
void for_each_string(unsigned k, unsigned n, F&& f) {
    std::vector<uint8_t> s(n);
    unsigned long long total = 1;
    for (unsigned i = 0; i < n; ++i) total *= k;
    for (unsigned long long idx = 0; idx < total; ++idx) {
        unsigned long long x = idx;
        for (unsigned i = 0; i < n; ++i) {
            s[i] = static_cast<uint8_t>('a' + x % k);
            x /= k;
        }
        f(s);
    }
}

// Types 2 and 3: accept the true array, and reject every array that differs
// from it. Uniqueness is what licenses the second half.
void check_accept_and_perturb(const std::vector<uint8_t>& s, const char* label) {
    const size_t n = s.size();
    if (n < 2) return;
    const std::vector<sac::Index> sa = sac::build_sa_bruteforce(s.data(), n);

    ++checks;
    const sac::VerifyResult r = sac::verify_sa(s.data(), sa.data(), n);
    if (!r.ok) {
        fail(std::string(label) + ": rejected the true suffix array: " + r.error);
        return;
    }

    // Every transposition produces a different array, so every one must be
    // rejected. Capped for long inputs to keep the pair count linear-ish.
    const size_t limit = std::min<size_t>(n, 40);
    for (size_t i = 0; i < limit; ++i) {
        for (size_t j = i + 1; j < limit; ++j) {
            std::vector<sac::Index> bad = sa;
            std::swap(bad[i], bad[j]);
            ++checks;
            if (sac::verify_sa(s.data(), bad.data(), n).ok) {
                fail(std::string(label) + ": accepted an array with entries " +
                     std::to_string(i) + " and " + std::to_string(j) + " swapped");
            }
        }
    }

    // A duplicated entry, and an out-of-range entry: both must fail pass 1.
    {
        std::vector<sac::Index> dup = sa;
        dup[1] = dup[0];
        ++checks;
        if (sac::verify_sa(s.data(), dup.data(), n).ok) {
            fail(std::string(label) + ": accepted an array with a duplicated entry");
        }
    }
    for (sac::Index v : {static_cast<sac::Index>(-1), static_cast<sac::Index>(n)}) {
        std::vector<sac::Index> oob = sa;
        oob[n / 2] = v;
        ++checks;
        if (sac::verify_sa(s.data(), oob.data(), n).ok) {
            fail(std::string(label) + ": accepted an array containing " + std::to_string(v));
        }
    }
    // A rotation: still a permutation, so this one has to be caught by pass 2.
    {
        std::vector<sac::Index> rot = sa;
        std::rotate(rot.begin(), rot.begin() + 1, rot.end());
        ++checks;
        if (sac::verify_sa(s.data(), rot.data(), n).ok) {
            fail(std::string(label) + ": accepted a rotated array");
        }
    }
    // Reversal, for the same reason.
    {
        std::vector<sac::Index> rev = sa;
        std::reverse(rev.begin(), rev.end());
        ++checks;
        if (sac::verify_sa(s.data(), rev.data(), n).ok) {
            fail(std::string(label) + ": accepted a reversed array");
        }
    }
}

std::vector<uint8_t> from_string(const std::string& s) {
    return std::vector<uint8_t>(s.begin(), s.end());
}

std::vector<uint8_t> fibonacci_word(int order) {
    std::string a = "b", b = "a";
    for (int i = 0; i < order; ++i) {
        std::string next = b + a;
        a = b;
        b = next;
    }
    return from_string(b);
}

std::vector<uint8_t> thue_morse(size_t n) {
    std::vector<uint8_t> s(n);
    for (size_t i = 0; i < n; ++i) {
        s[i] = static_cast<uint8_t>('a' + (__builtin_popcountll(i) & 1));
    }
    return s;
}

}  // namespace

int main() {
    std::printf("== layer 1: all strings, all permutations ==\n");
    // Binary to length 7 and ternary to length 6 keeps this around a second
    // while still covering 1.25M verifier verdicts.
    for (unsigned n = 1; n <= 7; ++n) {
        for_each_string(2, n, check_all_permutations);
    }
    std::printf("  binary, lengths 1..7: done\n");
    for (unsigned n = 1; n <= 6; ++n) {
        for_each_string(3, n, check_all_permutations);
    }
    std::printf("  ternary, lengths 1..6: done\n");

    std::printf("== degenerate lengths ==\n");
    {
        ++checks;
        if (!sac::verify_sa(nullptr, nullptr, 0).ok) fail("rejected the empty text");
        const std::vector<uint8_t> one = from_string("a");
        const sac::Index zero = 0;
        ++checks;
        if (!sac::verify_sa(one.data(), &zero, 1).ok) fail("rejected SA of a 1-byte text");
        const sac::Index wrong = 1;
        ++checks;
        if (sac::verify_sa(one.data(), &wrong, 1).ok) fail("accepted [1] for a 1-byte text");
        std::printf("  n = 0 and n = 1: done\n");
    }

    std::printf("== layer 2: shapes induced sorting is fragile about ==\n");
    {
        check_accept_and_perturb(from_string(std::string(64, 'a')), "a^64");
        check_accept_and_perturb(from_string(std::string(63, 'a') + "b"), "a^63 b");
        check_accept_and_perturb(from_string("b" + std::string(63, 'a')), "b a^63");
        std::string ab;
        for (int i = 0; i < 32; ++i) ab += "ab";
        check_accept_and_perturb(from_string(ab), "(ab)^32");
        check_accept_and_perturb(fibonacci_word(10), "fibonacci word");
        check_accept_and_perturb(thue_morse(64), "thue-morse");
        check_accept_and_perturb(from_string("mississippi"), "mississippi");
        // Every byte value except the reserved 0x00, to exercise the full range
        // including bytes >= 0x80 under unsigned comparison.
        std::vector<uint8_t> all_bytes(255);
        for (size_t i = 0; i < 255; ++i) all_bytes[i] = static_cast<uint8_t>(i + 1);
        check_accept_and_perturb(all_bytes, "all 255 non-zero bytes");
        std::printf("  structured inputs: done\n");
    }

    std::printf("== layer 3: random strings ==\n");
    {
        std::mt19937 rng(12345);
        for (unsigned sigma : {2u, 4u, 26u}) {
            for (int trial = 0; trial < 20; ++trial) {
                const size_t n = 2 + rng() % 63;
                std::vector<uint8_t> s(n);
                for (size_t i = 0; i < n; ++i) {
                    s[i] = static_cast<uint8_t>('a' + rng() % sigma);
                }
                check_accept_and_perturb(s, "random");
            }
        }
        std::printf("  60 random strings over sigma 2, 4, 26: done\n");
    }

    std::printf("\n%d verifier verdicts checked, %d failure(s)\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
