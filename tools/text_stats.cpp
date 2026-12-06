// text_stats: byte inspection of a text
// Prints out helpful information about the text (length, alphabet, histogram, etc.)
// NOTE: 0x00 must be absent: this value is reserved for the sentinel in custom implementation.

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <string>
#include <vector>

#include "common/alphabet.hpp"
#include "common/cli.hpp"
#include "common/mapped_file.hpp"

namespace {

void usage() {
    std::fputs(
        "usage: text_stats [options] <file>\n"
        "\n"
        "options:\n"
        "  --prefix=N        inspect only the first N bytes (suffixes K/M/G are\n"
        "                    binary: 1M = 1048576); 0 or absent means whole file\n"
        "  --hist            print the full histogram of bytes that occur\n"
        "  --json            emit machine-readable output instead of a report\n"
        "  --require-nul-free  exit 1 if the text contains a 0x00 byte\n"
        "  -h, --help        show this message\n",
        stderr);
}

// Renders a byte as a short printable token, e.g. 'A', "\n", "\x8f".
std::string byte_label(unsigned b) {
    switch (b) {
        case '\n': return "'\\n'";
        case '\r': return "'\\r'";
        case '\t': return "'\\t'";
        case ' ': return "' '";
        default: break;
    }
    if (b > 0x20 && b < 0x7f) {
        return std::string("'") + static_cast<char>(b) + "'";
    }
    return "";  // non-printable
}

void print_rows(const sac::TextStats& st, const std::vector<unsigned>& order, size_t limit) {
    const size_t shown = std::min(limit, order.size());
    for (size_t i = 0; i < shown; ++i) {
        const unsigned b = order[i];
        const double pct = 100.0 * static_cast<double>(st.hist[b]) / static_cast<double>(st.n);
        std::printf("  0x%02x %-6s %14llu  %6.2f%%\n", b, byte_label(b).c_str(),
                    static_cast<unsigned long long>(st.hist[b]), pct);
    }
    if (shown < order.size()) {
        std::printf("  ... %zu further byte value(s); use --hist to see all\n",
                    order.size() - shown);
    }
}

void emit_json(const char* path, const sac::TextStats& st) {
    std::printf("{\n");
    std::printf("  \"path\": \"%s\",\n", path);
    std::printf("  \"n\": %llu,\n", static_cast<unsigned long long>(st.n));
    std::printf("  \"sigma\": %u,\n", st.sigma);
    std::printf("  \"min_byte\": %d,\n", st.min_byte);
    std::printf("  \"max_byte\": %d,\n", st.max_byte);
    std::printf("  \"has_nul\": %s,\n", st.has_nul() ? "true" : "false");
    std::printf("  \"has_high_bytes\": %s,\n", st.has_high_bytes() ? "true" : "false");
    std::printf("  \"h0_bits\": %.6f,\n", st.entropy_bits());
    std::printf("  \"hist\": {");
    bool first = true;
    for (unsigned b = 0; b < 256; ++b) {
        if (st.hist[b] == 0) continue;
        std::printf("%s\n    \"%u\": %llu", first ? "" : ",", b,
                    static_cast<unsigned long long>(st.hist[b]));
        first = false;
    }
    std::printf("%s}\n}\n", first ? "" : "\n  ");
}

}  // namespace

int main(int argc, char** argv) {
    size_t prefix = 0;
    bool want_hist = false;
    bool want_json = false;
    bool require_nul_free = false;
    const char* path = nullptr;

    for (int i = 1; i < argc; ++i) {
        const char* a = argv[i];
        if (std::strncmp(a, "--prefix=", 9) == 0) {
            if (!sac::parse_size(a + 9, &prefix)) {
                std::fprintf(stderr, "text_stats: bad --prefix value '%s'\n", a + 9);
                return 2;
            }
        } else if (std::strcmp(a, "--hist") == 0) {
            want_hist = true;
        } else if (std::strcmp(a, "--json") == 0) {
            want_json = true;
        } else if (std::strcmp(a, "--require-nul-free") == 0) {
            require_nul_free = true;
        } else if (std::strcmp(a, "-h") == 0 || std::strcmp(a, "--help") == 0) {
            usage();
            return 0;
        } else if (a[0] == '-' && a[1] != '\0') {
            std::fprintf(stderr, "text_stats: unknown option '%s'\n", a);
            usage();
            return 2;
        } else if (path == nullptr) {
            path = a;
        } else {
            std::fprintf(stderr, "text_stats: unexpected extra argument '%s'\n", a);
            return 2;
        }
    }

    if (path == nullptr) {
        usage();
        return 2;
    }

    sac::TextStats st;
    try {
        const sac::MappedFile text = sac::MappedFile::open(path, prefix);
        st = sac::compute_stats(text.data(), text.size());
    } catch (const std::exception& e) {
        std::fprintf(stderr, "text_stats: %s\n", e.what());
        return 2;
    }

    if (want_json) {
        emit_json(path, st);
    } else {
        std::printf("path        %s\n", path);
        std::printf("length      %llu bytes (%.2f MiB)\n",
                    static_cast<unsigned long long>(st.n),
                    static_cast<double>(st.n) / (1024.0 * 1024.0));
        if (st.n == 0) {
            std::printf("alphabet    empty text\n");
        } else {
            std::printf("alphabet    %u distinct byte(s), range 0x%02x..0x%02x\n", st.sigma,
                        static_cast<unsigned>(st.min_byte), static_cast<unsigned>(st.max_byte));
            std::printf("H0          %.4f bits/symbol\n", st.entropy_bits());
        }
        std::printf("NUL 0x00    %s\n", st.has_nul() ? "PRESENT -- sentinel 0x00 is unusable"
                                                     : "absent (sentinel 0x00 is safe)");
        std::printf("high bytes  %s\n", st.has_high_bytes()
                                            ? "present -- comparisons must be unsigned"
                                            : "absent");

        if (st.n != 0) {
            std::vector<unsigned> order;
            order.reserve(st.sigma);
            for (unsigned b = 0; b < 256; ++b) {
                if (st.hist[b] != 0) order.push_back(b);
            }
            if (want_hist) {
                std::printf("histogram (ascending byte value)\n");
                print_rows(st, order, order.size());
            } else {
                std::stable_sort(order.begin(), order.end(),
                                 [&st](unsigned x, unsigned y) { return st.hist[x] > st.hist[y]; });
                std::printf("most frequent bytes\n");
                print_rows(st, order, 10);
            }
        }
    }

    if (require_nul_free && st.has_nul()) {
        std::fprintf(stderr, "text_stats: %s contains 0x00; remap it before building\n", path);
        return 1;
    }
    return 0;
}
