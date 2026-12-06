#include "common/cli.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>

namespace sac {

bool parse_size(const char* s, size_t* out) {
    char* end = nullptr;
    const unsigned long long v = std::strtoull(s, &end, 10);
    if (end == s) return false;

    std::string suffix(end);
    std::transform(suffix.begin(), suffix.end(), suffix.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });

    unsigned long long mult = 1;
    if (suffix.empty() || suffix == "B") {
        mult = 1;
    } else if (suffix == "K" || suffix == "KB" || suffix == "KIB") {
        mult = 1ull << 10;
    } else if (suffix == "M" || suffix == "MB" || suffix == "MIB") {
        mult = 1ull << 20;
    } else if (suffix == "G" || suffix == "GB" || suffix == "GIB") {
        mult = 1ull << 30;
    } else {
        return false;
    }

    *out = static_cast<size_t>(v * mult);
    return true;
}

std::string escape_bytes(const uint8_t* p, size_t n) {
    std::string out;
    out.reserve(n + 8);
    for (size_t i = 0; i < n; ++i) {
        const uint8_t b = p[i];
        switch (b) {
            case '\n': out += "\\n"; continue;
            case '\t': out += "\\t"; continue;
            case '\r': out += "\\r"; continue;
            case '\\': out += "\\\\"; continue;
            default: break;
        }
        if (b >= 0x20 && b < 0x7f) {
            out += static_cast<char>(b);
        } else {
            char buf[5];
            std::snprintf(buf, sizeof(buf), "\\x%02x", b);
            out += buf;
        }
    }
    return out;
}

}  // namespace sac
