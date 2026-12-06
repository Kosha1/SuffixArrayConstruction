/*
sa_verify: check that a .sa32 file is the the suffix array of a text.
This tool is independent of comparing the suffix array with that of bruteforce
algorithm or external libraries.
Only requires text and .sa32 file
CLI tool around /verify/sa_verify

exit status: 0 valid, 1 invalid, 2 could not check.
*/

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <exception>
#include <string>

#include "common/cli.hpp"
#include "common/hash.hpp"
#include "common/mapped_file.hpp"
#include "common/sa_io.hpp"
#include "verify/sa_verify.hpp"

namespace {

constexpr size_t kDefaultContext = 48;

void usage() {
    std::fputs(
        "usage: sa_verify [options] <text> <file.sa32>\n"
        "\n"
        "options:\n"
        "  --prefix=N        check against the first N bytes of the text only\n"
        "  --context=K       bytes of suffix to show on failure (default 48)\n"
        "  --no-verify-hash  skip the .sa32 entry hash check on open\n"
        "  --skip-text-hash  do not require the file's recorded text to match\n"
        "  -h, --help        show this message\n"
        "\n"
        "exit status: 0 valid, 1 invalid, 2 error\n",
        stderr);
}

}  // namespace

int main(int argc, char** argv) {
    size_t prefix = 0;
    size_t context = kDefaultContext;
    bool verify_hash = true;
    bool check_text_hash = true;
    const char* text_path = nullptr;
    const char* sa_path = nullptr;

    for (int i = 1; i < argc; ++i) {
        const char* a = argv[i];
        if (std::strncmp(a, "--prefix=", 9) == 0) {
            if (!sac::parse_size(a + 9, &prefix)) {
                std::fprintf(stderr, "sa_verify: bad --prefix value '%s'\n", a + 9);
                return 2;
            }
        } else if (std::strncmp(a, "--context=", 10) == 0) {
            if (!sac::parse_size(a + 10, &context)) {
                std::fprintf(stderr, "sa_verify: bad --context value '%s'\n", a + 10);
                return 2;
            }
        } else if (std::strcmp(a, "--no-verify-hash") == 0) {
            verify_hash = false;
        } else if (std::strcmp(a, "--skip-text-hash") == 0) {
            check_text_hash = false;
        } else if (std::strcmp(a, "-h") == 0 || std::strcmp(a, "--help") == 0) {
            usage();
            return 0;
        } else if (a[0] == '-' && a[1] != '\0') {
            std::fprintf(stderr, "sa_verify: unknown option '%s'\n", a);
            usage();
            return 2;
        } else if (text_path == nullptr) {
            text_path = a;
        } else if (sa_path == nullptr) {
            sa_path = a;
        } else {
            std::fprintf(stderr, "sa_verify: unexpected extra argument '%s'\n", a);
            return 2;
        }
    }

    if (text_path == nullptr || sa_path == nullptr) {
        usage();
        return 2;
    }

    try {
        const sac::MappedFile text = sac::MappedFile::open(text_path, prefix);
        const sac::MappedSa sa = sac::MappedSa::open(sa_path, verify_hash);

        if (check_text_hash) {
            sa.require_text_hash(sac::hash_bytes(text.data(), text.size()), text_path);
        }
        if (sa.size() != text.size()) {
            std::printf("INVALID: %s holds %zu entries but the text is %zu bytes\n", sa_path,
                        sa.size(), text.size());
            return 1;
        }

        const auto t0 = std::chrono::steady_clock::now();
        const sac::VerifyResult r = sac::verify_sa(text.data(), sa.data(), sa.size());
        const auto t1 = std::chrono::steady_clock::now();
        const double secs = std::chrono::duration<double>(t1 - t0).count();

        if (r.ok) {
            std::printf("valid: %zu entries are the suffix array of %s\n", sa.size(), text_path);
            std::printf("checked in %.3f s", secs);
            if (secs > 0.0 && sa.size() > 0) {
                std::printf("  (%.1f MB/s)",
                            static_cast<double>(sa.size()) / secs / (1024.0 * 1024.0));
            }
            std::printf("\n");
            return 0;
        }

        std::printf("INVALID: %s\n", r.error.c_str());

        // Show the mismatched suffixes involved
        const size_t i = r.position;
        for (size_t k = i; k < std::min(i + 2, sa.size()); ++k) {
            const size_t p = static_cast<size_t>(sa[k]);
            if (p >= text.size()) continue;
            const size_t avail = text.size() - p;
            std::printf("  SA[%zu] = %zu: %s%s\n", k, p,
                        sac::escape_bytes(text.data() + p, std::min(context, avail)).c_str(),
                        avail > context ? "..." : "");
        }
        return 1;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "sa_verify: %s\n", e.what());
        return 2;
    }
}
