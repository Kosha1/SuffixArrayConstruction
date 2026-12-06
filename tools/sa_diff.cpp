/*
sa_diff: compare two .sa32 files.
Exit codes: 0 identical, 1 differ, 2 could not compare.
*/

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <exception>
#include <string>

#include "common/cli.hpp"
#include "common/hash.hpp"
#include "common/mapped_file.hpp"
#include "common/sa_io.hpp"

namespace {

constexpr size_t kDefaultMaxReport = 5;
constexpr size_t kDefaultContext = 32;

void usage() {
    std::fputs(
        "usage: sa_diff [options] <a.sa32> <b.sa32>\n"
        "\n"
        "options:\n"
        "  --text=FILE        show the suffixes involved in each mismatch\n"
        "  --context=K        bytes of each suffix to show (default 32)\n"
        "  --max-report=N     mismatches to print (default 5, 0 means all)\n"
        "  --no-verify        skip re-hashing the entry arrays on open\n"
        "  -h, --help         show this message\n"
        "\n"
        "exit status: 0 identical, 1 differ, 2 error\n",
        stderr);
}

}  // namespace

int main(int argc, char** argv) {
    std::string text_path;
    size_t context = kDefaultContext;
    size_t max_report = kDefaultMaxReport;
    bool verify = true;
    const char* path_a = nullptr;
    const char* path_b = nullptr;

    for (int i = 1; i < argc; ++i) {
        const char* a = argv[i];
        if (std::strncmp(a, "--text=", 7) == 0) {
            text_path = a + 7;
        } else if (std::strncmp(a, "--context=", 10) == 0) {
            if (!sac::parse_size(a + 10, &context)) {
                std::fprintf(stderr, "sa_diff: bad --context value '%s'\n", a + 10);
                return 2;
            }
        } else if (std::strncmp(a, "--max-report=", 13) == 0) {
            if (!sac::parse_size(a + 13, &max_report)) {
                std::fprintf(stderr, "sa_diff: bad --max-report value '%s'\n", a + 13);
                return 2;
            }
        } else if (std::strcmp(a, "--no-verify") == 0) {
            verify = false;
        } else if (std::strcmp(a, "-h") == 0 || std::strcmp(a, "--help") == 0) {
            usage();
            return 0;
        } else if (a[0] == '-' && a[1] != '\0') {
            std::fprintf(stderr, "sa_diff: unknown option '%s'\n", a);
            usage();
            return 2;
        } else if (path_a == nullptr) {
            path_a = a;
        } else if (path_b == nullptr) {
            path_b = a;
        } else {
            std::fprintf(stderr, "sa_diff: unexpected extra argument '%s'\n", a);
            return 2;
        }
    }

    if (path_a == nullptr || path_b == nullptr) {
        usage();
        return 2;
    }

    try {
        const sac::MappedSa a = sac::MappedSa::open(path_a, verify);
        const sac::MappedSa b = sac::MappedSa::open(path_b, verify);

        // Check header records to see if suffix arrays come from different texts: meaningless comparison
        if (a.header().text_hash != b.header().text_hash) {
            std::fprintf(stderr,
                         "sa_diff: these arrays were built from different texts\n"
                         "  %s records text hash 0x%016llx\n"
                         "  %s records text hash 0x%016llx\n",
                         path_a, static_cast<unsigned long long>(a.header().text_hash), path_b,
                         static_cast<unsigned long long>(b.header().text_hash));
            return 2;
        }

        sac::MappedFile text;
        if (!text_path.empty()) {
            text = sac::MappedFile::open(text_path);
            a.require_text_hash(sac::hash_bytes(text.data(), text.size()), text_path);
        }

        if (a.size() != b.size()) {
            std::printf("differ: lengths %zu vs %zu\n", a.size(), b.size());
            return 1;
        }

        const size_t n = a.size();
        size_t mismatches = 0;
        size_t reported = 0;
        size_t first = 0;

        for (size_t i = 0; i < n; ++i) {
            if (a[i] == b[i]) continue;
            if (mismatches == 0) first = i;
            ++mismatches;
            if (max_report == 0 || reported < max_report) {
                std::printf("differ at i=%zu: %lld vs %lld\n", i, static_cast<long long>(a[i]),
                            static_cast<long long>(b[i]));
                if (!text_path.empty()) {
                    for (int which = 0; which < 2; ++which) {
                        const sac::Index p = which == 0 ? a[i] : b[i];
                        const size_t pos = static_cast<size_t>(p);
                        if (pos > text.size()) {
                            std::printf("    %s: <offset out of range for this text>\n",
                                        which == 0 ? path_a : path_b);
                            continue;
                        }
                        const size_t avail = text.size() - pos;
                        std::printf("    %s: %s%s\n", which == 0 ? "a" : "b",
                                    sac::escape_bytes(text.data() + pos,
                                                      std::min(context, avail))
                                        .c_str(),
                                    avail > context ? "..." : "");
                    }
                }
                ++reported;
            }
        }

        if (mismatches == 0) {
            std::printf("identical: %zu entries\n", n);
            return 0;
        }
        std::printf("differ: %zu of %zu entries, first at i=%zu\n", mismatches, n, first);
        return 1;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "sa_diff: %s\n", e.what());
        return 2;
    }
}
