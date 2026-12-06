/*
sa_build: construct a suffix array and optionally write it to a .sa32 file.
Unifying interface for all suffix array construction algorithms
*/

#include <chrono>
#include <cstdio>
#include <cstring>
#include <exception>
#include <string>
#include <vector>

#include "baselines/baselines.hpp"
#include "common/cli.hpp"
#include "common/hash.hpp"
#include "common/mapped_file.hpp"
#include "common/sa_bruteforce.hpp"
#include "common/sa_io.hpp"
#include "sais/sais_naive.hpp"
#include "sais/sais_opt.hpp"
#include "common/sa_profile.hpp"
#include "skew/skew_naive.hpp"
#include "skew/skew_opt.hpp"
#include "verify/sa_verify.hpp"

namespace {

// Enforce text length cap of 2^20 bytes for bruteforce algorithm (disabled with --force flag)
constexpr size_t kNaiveMaxN = size_t{1} << 20;

void usage() {
    std::fputs(
        "usage: sa_build [options] <text>\n"
        "\n"
        "options:\n"
        "  --algo=NAME     naive | sais-naive | sais-opt | skew-naive |\n"
        "                  skew-opt | divsufsort | libsais   (default naive)\n"
        "  --out=FILE      write the suffix array to FILE (.sa32)\n"
        "  --prefix=N      build from the first N bytes only (1M = 1048576)\n"
        "  --verify        independently check the result before writing it\n"
        "  --profile       print the stage breakdown (needs a -prof build)\n"
        "  --force         let 'naive' run on more than 2^20 bytes\n"
        "  -h, --help      show this message\n"
        "\n"
        "algorithms:\n"
        "  naive        std::sort over suffix positions; the reference answer\n"
        "  sais-naive   this project's SA-IS, unoptimized reference\n"
        "  sais-opt     this project's SA-IS, the version being optimized\n"
        "  skew-naive   this project's skew, unoptimized reference\n"
        "  skew-opt     this project's skew, the version being optimized\n"
        "  divsufsort   libdivsufsort, single-threaded\n"
        "  libsais      libsais, single-threaded\n",
        stderr);
}

std::vector<sac::Index> build(const std::string& algo, const uint8_t* text, size_t n) {
    if (algo == "naive") return sac::build_sa_bruteforce(text, n);
    if (algo == "sais-naive") return sac::build_sa_sais_naive(text, n);
    if (algo == "sais-opt") return sac::build_sa_sais_opt(text, n);
    if (algo == "skew-naive") return sac::build_sa_skew_naive(text, n);
    if (algo == "skew-opt") return sac::build_sa_skew_opt(text, n);
    if (algo == "divsufsort") return sac::build_sa_divsufsort(text, n);
    if (algo == "libsais") return sac::build_sa_libsais(text, n);
    throw std::runtime_error("unknown algorithm '" + algo +
                             "' (expected naive, sais-naive, sais-opt, "
                             "skew-naive, skew-opt, divsufsort or libsais)");
}

}  // namespace

int main(int argc, char** argv) {
    std::string algo = "naive";
    std::string out;
    size_t prefix = 0;
    bool force = false;
    bool verify = false;
    bool profile = false;
    const char* text_path = nullptr;

    for (int i = 1; i < argc; ++i) {
        const char* a = argv[i];
        if (std::strncmp(a, "--algo=", 7) == 0) {
            algo = a + 7;
        } else if (std::strncmp(a, "--out=", 6) == 0) {
            out = a + 6;
        } else if (std::strncmp(a, "--prefix=", 9) == 0) {
            if (!sac::parse_size(a + 9, &prefix)) {
                std::fprintf(stderr, "sa_build: bad --prefix value '%s'\n", a + 9);
                return 2;
            }
        } else if (std::strcmp(a, "--verify") == 0) {
            verify = true;
        } else if (std::strcmp(a, "--profile") == 0) {
            profile = true;
        } else if (std::strcmp(a, "--force") == 0) {
            force = true;
        } else if (std::strcmp(a, "-h") == 0 || std::strcmp(a, "--help") == 0) {
            usage();
            return 0;
        } else if (a[0] == '-' && a[1] != '\0') {
            std::fprintf(stderr, "sa_build: unknown option '%s'\n", a);
            usage();
            return 2;
        } else if (text_path == nullptr) {
            text_path = a;
        } else {
            std::fprintf(stderr, "sa_build: unexpected extra argument '%s'\n", a);
            return 2;
        }
    }

    if (text_path == nullptr) {
        usage();
        return 2;
    }
    if (algo != "naive" && algo != "sais-naive" && algo != "sais-opt" &&
        algo != "skew-naive" && algo != "skew-opt" && algo != "divsufsort" &&
        algo != "libsais") {
        std::fprintf(stderr,
                     "sa_build: unknown algorithm '%s' (expected naive, sais-naive, "
                     "sais-opt, skew-naive, skew-opt, divsufsort or libsais)\n",
                     algo.c_str());
        return 2;
    }

    try {
        const sac::MappedFile text = sac::MappedFile::open(text_path, prefix);
        const size_t n = text.size();

        if (algo == "naive" && n > kNaiveMaxN && !force) {
            std::fprintf(stderr,
                         "sa_build: %zu bytes is beyond the %zu-byte cap for 'naive', whose "
                         "comparator is O(lcp) per comparison.\n"
                         "          Use --prefix to shrink the input, or --force to insist.\n",
                         n, kNaiveMaxN);
            return 2;
        }

        const uint64_t text_hash = sac::hash_bytes(text.data(), n);

        sac::prof::reset();
        const auto t0 = std::chrono::steady_clock::now();
        const std::vector<sac::Index> sa = build(algo, text.data(), n);
        const auto t1 = std::chrono::steady_clock::now();
        const double secs = std::chrono::duration<double>(t1 - t0).count();

        std::printf("text         %s\n", text_path);
        std::printf("n            %zu\n", n);
        std::printf("algorithm    %s\n", algo.c_str());
        std::printf("build time   %.3f s", secs);
        if (secs > 0.0 && n > 0) {
            std::printf("  (%.2f MB/s)", static_cast<double>(n) / secs / (1024.0 * 1024.0));
        }
        std::printf("\n");
        std::printf("text hash    0x%016llx\n", static_cast<unsigned long long>(text_hash));
        std::printf("sa hash      0x%016llx\n",
                    static_cast<unsigned long long>(
                        sac::hash_bytes(sa.data(), sa.size() * sizeof(sac::Index))));

        if (profile) {
            sac::prof::report(stdout, secs);
        }

        if (verify) {
            const auto v0 = std::chrono::steady_clock::now();
            const sac::VerifyResult v = sac::verify_sa(text.data(), sa.data(), sa.size());
            const auto v1 = std::chrono::steady_clock::now();
            if (!v.ok) {
                std::fprintf(stderr, "sa_build: the result is NOT the suffix array of %s: %s\n",
                             text_path, v.error.c_str());
                return 1;
            }
            std::printf("verified     yes, in %.3f s (independent of the baselines)\n",
                        std::chrono::duration<double>(v1 - v0).count());
        }

        if (!out.empty()) {
            sac::write_sa(out, sa.data(), sa.size(), text_hash);
            std::printf("wrote        %s (%zu bytes)\n", out.c_str(),
                        sac::kSaHeaderBytes + sa.size() * sizeof(sac::Index));
        }
    } catch (const std::exception& e) {
        std::fprintf(stderr, "sa_build: %s\n", e.what());
        return 2;
    }
    return 0;
}
