/*
    Exhaustive and structured unit testing of every suffix array construction algorithm in this project.
    Unit tests are performed on synthetic data, not english text, to check all edge cases

    3 types of synthetic data the algorithms are tested on:
        1.  Exhaustive: every string over alphabets of size 2, 3 and 4, up to
            lengths that keep the run under a few seconds, against brute force.
        2.  Structured: the shapes that stress LMS classification: runs of one
            character, periodicity, Fibonacci and Thue-Morse words, sawtooths.
        3.  Random: longer strings over several alphabet sizes.

    All construction algorithms are checked against every input data type.
    Shorter text input SAs are verified against bruteforce algorithms results and sa_verify
    Longer text input SAs are only verified against sa_verify
*/

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

#include "common/sa_bruteforce.hpp"
#include "sais/sais_naive.hpp"
#include "sais/sais_opt.hpp"
#include "skew/skew_naive.hpp"
#include "skew/skew_opt.hpp"
#include "verify/sa_verify.hpp"

namespace {


using Builder = std::vector<sac::Index> (*)(const uint8_t*, size_t);
struct Impl {
    const char* name;
    Builder build;
};
constexpr Impl kImpls[] = {
    {"sais-naive", &sac::build_sa_sais_naive},
    {"sais-opt", &sac::build_sa_sais_opt},
    {"skew-naive", &sac::build_sa_skew_naive},
    {"skew-opt", &sac::build_sa_skew_opt},
};

int failures = 0;
long long cases = 0;

std::string show(const std::vector<uint8_t>& s) {
    std::string out;
    for (uint8_t c : s) {
        if (c >= 0x20 && c < 0x7f) {
            out += static_cast<char>(c);
        } else {
            char buf[8];
            std::snprintf(buf, sizeof(buf), "\\x%02x", c);
            out += buf;
        }
    }
    return out;
}

std::string show(const std::vector<sac::Index>& v, size_t limit = 24) {
    std::string out = "[";
    for (size_t i = 0; i < v.size() && i < limit; ++i) {
        if (i) out += ",";
        out += std::to_string(v[i]);
    }
    if (v.size() > limit) out += ",...";
    return out + "]";
}

void fail(const std::string& what) {
    if (failures < 10) std::printf("  FAIL  %s\n", what.c_str());
    ++failures;
}

// Shorter text SAs are checked against both brute force reference and sa_verify
void check_against_brute_force(const std::vector<uint8_t>& s, const char* label) {
    const size_t n = s.size();
    const std::vector<sac::Index> expected = sac::build_sa_bruteforce(s.data(), n);

    for (const Impl& impl : kImpls) {
        ++cases;
        const std::string where = std::string(impl.name) + " " + label + " '" + show(s) + "'";

        std::vector<sac::Index> mine;
        try {
            mine = impl.build(s.data(), n);
        } catch (const std::exception& e) {
            fail(where + ": threw: " + e.what());
            continue;
        }

        if (mine.size() != n) {
            fail(where + ": returned " + std::to_string(mine.size()) + " entries, expected " +
                 std::to_string(n));
            continue;
        }
        if (mine != expected) {
            size_t at = 0;
            while (at < n && mine[at] == expected[at]) ++at;
            fail(where + ": first difference at " + std::to_string(at) + "; got " + show(mine) +
                 ", expected " + show(expected));
            continue;
        }
        const sac::VerifyResult v = sac::verify_sa(s.data(), mine.data(), n);
        if (!v.ok) fail(where + ": verifier rejected it: " + v.error);
    }
}

// sa_verify only, for inputs too long for brute force to be comfortable.
void check_verified(const std::vector<uint8_t>& s, const char* label) {
    for (const Impl& impl : kImpls) {
        ++cases;
        const std::vector<sac::Index> mine = impl.build(s.data(), s.size());
        const sac::VerifyResult v = sac::verify_sa(s.data(), mine.data(), s.size());
        if (!v.ok) {
            fail(std::string(impl.name) + " " + label + " (n=" + std::to_string(s.size()) +
                 "): " + v.error);
        }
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
            // 'a' upwards: never 0x00, which is reserved for the sentinel.
            s[i] = static_cast<uint8_t>('a' + x % k);
            x /= k;
        }
        f(s);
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
    std::printf("== layer 1: every short string, every implementation, against brute force ==\n");
    struct Sweep {
        unsigned sigma;
        unsigned max_len;
    };
    for (const Sweep& sw : {Sweep{2, 16}, Sweep{3, 10}, Sweep{4, 8}}) {
        for (unsigned n = 1; n <= sw.max_len; ++n) {
            for_each_string(sw.sigma, n, [](const std::vector<uint8_t>& s) {
                check_against_brute_force(s, "exhaustive");
            });
        }
        std::printf("  sigma %u, lengths 1..%u: done\n", sw.sigma, sw.max_len);
    }

    std::printf("== degenerate inputs ==\n");
    {
        const std::vector<uint8_t> empty;
        for (const Impl& impl : kImpls) {
            ++cases;
            if (!impl.build(empty.data(), 0).empty()) {
                fail(std::string(impl.name) + ": the empty text did not produce an empty array");
            }
        }
        check_against_brute_force(from_string("a"), "single character");
        std::printf("  n = 0 and n = 1: done\n");

        // A text containing the reserved sentinel value must be refused rather than silently mis-sorted.
        const std::vector<uint8_t> with_nul = {'a', 0, 'b'};
        for (const Impl& impl : kImpls) {
            ++cases;
            bool threw = false;
            try {
                impl.build(with_nul.data(), with_nul.size());
            } catch (const std::invalid_argument&) {
                threw = true;
            }
            if (!threw) fail(std::string(impl.name) + ": a text containing 0x00 was accepted");
        }
        std::printf("  0x00 in the text is refused: done\n");
    }

    std::printf("== layer 2: shapes that stress induced sorting ==\n");
    {
        for (size_t n : {2u, 3u, 7u, 64u, 255u, 1000u}) {
            check_against_brute_force(from_string(std::string(n, 'a')), "a^n");
            check_against_brute_force(from_string(std::string(n, 'a') + "b"), "a^n b");
            check_against_brute_force(from_string("b" + std::string(n, 'a')), "b a^n");
        }
        for (int reps : {1, 2, 3, 16, 300}) {
            std::string ab, abc;
            for (int i = 0; i < reps; ++i) {
                ab += "ab";
                abc += "abc";
            }
            check_against_brute_force(from_string(ab), "(ab)^k");
            check_against_brute_force(from_string(abc), "(abc)^k");
        }
        for (int order = 1; order <= 16; ++order) {
            check_against_brute_force(fibonacci_word(order), "fibonacci");
        }
        for (size_t n : {4u, 16u, 64u, 1024u}) {
            check_against_brute_force(thue_morse(n), "thue-morse");
        }
        // Monotone runs: every position L-type, then every position S-type.
        for (size_t n : {16u, 255u, 1000u}) {
            std::vector<uint8_t> up(n), down(n);
            for (size_t i = 0; i < n; ++i) {
                up[i] = static_cast<uint8_t>(1 + (i % 255));
                down[i] = static_cast<uint8_t>(255 - (i % 255));
            }
            check_against_brute_force(up, "ascending");
            check_against_brute_force(down, "descending");
        }
        // Every byte value except the reserved 0x00.
        std::vector<uint8_t> all_bytes(255);
        for (size_t i = 0; i < 255; ++i) all_bytes[i] = static_cast<uint8_t>(i + 1);
        check_against_brute_force(all_bytes, "all 255 non-zero bytes");
        // A deep recursion: nested repetitions force many levels of naming.
        {
            std::string s = "ab";
            for (int i = 0; i < 10; ++i) s = s + s;
            check_against_brute_force(from_string(s), "(ab)^1024, deep recursion");
        }
        std::printf("  structured inputs: done\n");
    }

    std::printf("== layer 3: random strings ==\n");
    {
        std::mt19937 rng(20261116);
        for (unsigned sigma : {2u, 3u, 4u, 16u, 255u}) {
            for (int trial = 0; trial < 40; ++trial) {
                const size_t n = 1 + rng() % 2000;
                std::vector<uint8_t> s(n);
                for (size_t i = 0; i < n; ++i) {
                    s[i] = static_cast<uint8_t>(1 + rng() % sigma);
                }
                check_against_brute_force(s, "random");
            }
        }
        // Longer, verifier only.
        for (unsigned sigma : {2u, 4u, 255u}) {
            std::vector<uint8_t> s(1 << 18);
            for (size_t i = 0; i < s.size(); ++i) {
                s[i] = static_cast<uint8_t>(1 + rng() % sigma);
            }
            check_verified(s, "random 256 KiB");
        }
        // Highly repetitive at scale: the worst case for recursion depth.
        {
            std::vector<uint8_t> s(1 << 18, 'a');
            check_verified(s, "a^262144");
            for (size_t i = 0; i < s.size(); i += 2) s[i] = 'b';
            check_verified(s, "(ba)^131072");
        }
        std::printf("  random and repetitive: done\n");
    }

    std::printf("\n%lld cases, %d failure(s)\n", cases, failures);
    return failures == 0 ? 0 : 1;
}
