#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace sac {

// Argument parsing and output formatting shared by the command line tools.

// Parses a byte count with an optional binary suffix (K/KB/KiB, M/MB/MiB,
// G/GB/GiB -- all powers of 1024, matching Pizza&Chili's own naming, where
// "50MB" means 50 * 2^20). Returns false if the whole string is not consumed.
bool parse_size(const char* s, size_t* out);

// Renders up to `n` bytes as a single readable line: printable ASCII verbatim,
// everything else as \n, \t, \r or \xNN. For showing suffixes next to their
// suffix array entries.
std::string escape_bytes(const uint8_t* p, size_t n);

}  // namespace sac
