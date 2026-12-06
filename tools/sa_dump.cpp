// sa_dump: show the header and entries of a .sa32 file
// Optionally with the the suffix each index points to (requires --text flag)
// Useful for inspecting/debugging output results

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <string>

#include "common/cli.hpp"
#include "common/hash.hpp"
#include "common/mapped_file.hpp"
#include "common/sa_io.hpp"

namespace {

constexpr size_t kDefaultLimit = 40;
constexpr size_t kDefaultContext = 32;

void usage() {
    std::fputs(
        "usage: sa_dump [options] <file.sa32>\n"
        "\n"
        "options:\n"
        "  --text=FILE     show the suffix at each entry, read from FILE\n"
        "  --context=K     bytes of each suffix to show (default 32)\n"
        "  --range=A:B     show entries [A,B) instead of starting at 0\n"
        "  --limit=N       stop after N entries (default 40, 0 means no limit)\n"
        "  --header-only   print the header and nothing else\n"
        "  --no-verify     skip re-hashing the entry array on open\n"
        "  -h, --help      show this message\n",
        stderr);
}

bool parse_range(const char* s, size_t* lo, size_t* hi) {
    const char* colon = std::strchr(s, ':');
    if (colon == nullptr) return false;
    const std::string a(s, colon);
    const std::string b(colon + 1);
    if (a.empty() || b.empty()) return false;
    if (!sac::parse_size(a.c_str(), lo)) return false;
    if (!sac::parse_size(b.c_str(), hi)) return false;
    return *lo <= *hi;
}

}  // namespace

int main(int argc, char** argv) {
    std::string text_path;
    size_t context = kDefaultContext;
    size_t lo = 0;
    size_t hi = 0;
    bool have_range = false;
    size_t limit = kDefaultLimit;
    bool header_only = false;
    bool verify = true;
    const char* sa_path = nullptr;

    for (int i = 1; i < argc; ++i) {
        const char* a = argv[i];
        if (std::strncmp(a, "--text=", 7) == 0) {
            text_path = a + 7;
        } else if (std::strncmp(a, "--context=", 10) == 0) {
            if (!sac::parse_size(a + 10, &context)) {
                std::fprintf(stderr, "sa_dump: bad --context value '%s'\n", a + 10);
                return 2;
            }
        } else if (std::strncmp(a, "--range=", 8) == 0) {
            if (!parse_range(a + 8, &lo, &hi)) {
                std::fprintf(stderr, "sa_dump: bad --range value '%s' (expected A:B)\n", a + 8);
                return 2;
            }
            have_range = true;
        } else if (std::strncmp(a, "--limit=", 8) == 0) {
            if (!sac::parse_size(a + 8, &limit)) {
                std::fprintf(stderr, "sa_dump: bad --limit value '%s'\n", a + 8);
                return 2;
            }
        } else if (std::strcmp(a, "--header-only") == 0) {
            header_only = true;
        } else if (std::strcmp(a, "--no-verify") == 0) {
            verify = false;
        } else if (std::strcmp(a, "-h") == 0 || std::strcmp(a, "--help") == 0) {
            usage();
            return 0;
        } else if (a[0] == '-' && a[1] != '\0') {
            std::fprintf(stderr, "sa_dump: unknown option '%s'\n", a);
            usage();
            return 2;
        } else if (sa_path == nullptr) {
            sa_path = a;
        } else {
            std::fprintf(stderr, "sa_dump: unexpected extra argument '%s'\n", a);
            return 2;
        }
    }

    if (sa_path == nullptr) {
        usage();
        return 2;
    }

    try {
        const sac::MappedSa sa = sac::MappedSa::open(sa_path, verify);
        const sac::SaHeader& h = sa.header();

        std::printf("file         %s\n", sa_path);
        std::printf("n            %llu\n", static_cast<unsigned long long>(h.n));
        std::printf("version      %u\n", h.version);
        std::printf("index width  %u bytes\n", h.index_bytes);
        std::printf("sa hash      0x%016llx%s\n", static_cast<unsigned long long>(h.sa_hash),
                    verify ? " (verified)" : " (not checked)");
        std::printf("text hash    0x%016llx\n", static_cast<unsigned long long>(h.text_hash));

        sac::MappedFile text;
        if (!text_path.empty()) {
            text = sac::MappedFile::open(text_path);
            // A suffix array shown against the wrong text is worse than no
            // output at all, so this is fatal rather than a warning.
            sa.require_text_hash(sac::hash_bytes(text.data(), text.size()), text_path);
            std::printf("text         %s (%zu bytes, matches)\n", text_path.c_str(),
                        text.size());
        }
        if (header_only) return 0;

        const size_t n = sa.size();
        if (!have_range) {
            lo = 0;
            hi = n;
        }
        hi = std::min(hi, n);
        lo = std::min(lo, hi);
        const size_t end = (limit == 0) ? hi : std::min(hi, lo + limit);

        std::printf("\n%10s %12s", "i", "SA[i]");
        if (!text_path.empty()) std::printf("  suffix");
        std::printf("\n");

        for (size_t i = lo; i < end; ++i) {
            const sac::Index p = sa[i];
            std::printf("%10zu %12lld", i, static_cast<long long>(p));
            if (!text_path.empty()) {
                const size_t pos = static_cast<size_t>(p);
                if (pos > text.size()) {
                    std::printf("  <out of range for this text>");
                } else {
                    const size_t avail = text.size() - pos;
                    std::printf("  %s%s",
                                sac::escape_bytes(text.data() + pos, std::min(context, avail))
                                    .c_str(),
                                avail > context ? "..." : "");
                }
            }
            std::printf("\n");
        }
        if (end < hi) {
            std::printf("... %zu more entry/entries in range; raise --limit to see them\n",
                        hi - end);
        }
    } catch (const std::exception& e) {
        std::fprintf(stderr, "sa_dump: %s\n", e.what());
        return 2;
    }
    return 0;
}
