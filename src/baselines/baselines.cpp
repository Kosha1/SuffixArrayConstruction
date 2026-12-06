#include "baselines/baselines.hpp"

#include <divsufsort.h>
#include <libsais.h>

#include <limits>
#include <stdexcept>
#include <string>

namespace sac {
namespace {

void check_fits_int32(size_t n, const char* who) {
    if (n > static_cast<size_t>(std::numeric_limits<int32_t>::max())) {
        throw std::runtime_error(std::string(who) + ": " + std::to_string(n) +
                                 " bytes exceeds the 2^31-1 limit of its 32-bit interface");
    }
}

[[noreturn]] void report_failure(const char* who, int rc) {
    throw std::runtime_error(std::string(who) + " returned " + std::to_string(rc) +
                             " (non-zero means it failed)");
}

}  // namespace

std::vector<Index> build_sa_divsufsort(const uint8_t* text, size_t n) {
    check_fits_int32(n, "divsufsort");
    std::vector<Index> sa(n);
    if (n == 0) return sa;  // neither library documents n == 0

    const int rc = ::divsufsort(text, sa.data(), static_cast<int32_t>(n));
    if (rc != 0) report_failure("divsufsort", rc);
    return sa;
}

std::vector<Index> build_sa_libsais(const uint8_t* text, size_t n) {
    check_fits_int32(n, "libsais");
    std::vector<Index> sa(n);
    if (n == 0) return sa;

    // fs = 0: no extra space at the end of SA. freq = nullptr: we compute byte
    // frequencies ourselves in text_stats and do not need libsais's copy.
    const int rc = ::libsais(text, sa.data(), static_cast<int32_t>(n), 0, nullptr);
    if (rc != 0) report_failure("libsais", rc);
    return sa;
}

}  // namespace sac
