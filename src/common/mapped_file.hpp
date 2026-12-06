#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace sac {

// Read-only memory map of a file. Used for both texts and suffix array files,
// bytes, mapped once, never written.
//
// Text is handled as `uint8_t` throughout the project: suffix order must be by
// unsigned byte value, and `english` contains bytes >= 0x80, so a signed `char`
// would sort those suffixes incorrectly.
//
// Pages are pre-faulted at open time (MAP_POPULATE) so that construction timing
// measured later does not include page-in cost.
class MappedFile {
public:
    MappedFile() = default;
    ~MappedFile();

    MappedFile(MappedFile&& other) noexcept;
    MappedFile& operator=(MappedFile&& other) noexcept;
    MappedFile(const MappedFile&) = delete;
    MappedFile& operator=(const MappedFile&) = delete;

    // Maps `path` read-only, optionally truncating the view to the first
    // `max_bytes` bytes (0 means "whole file"). Throws std::runtime_error if the
    // file cannot be opened, stat-ed, or mapped. An empty file yields size() == 0
    // and data() == nullptr.
    static MappedFile open(const std::string& path, size_t max_bytes = 0);

    const uint8_t* data() const { return data_; }
    size_t size() const { return size_; }
    bool empty() const { return size_ == 0; }
    uint8_t operator[](size_t i) const { return data_[i]; }

private:
    const uint8_t* data_ = nullptr;  // mapping base, or nullptr when size_ == 0
    size_t size_ = 0;                // bytes visible through this object
    size_t mapped_ = 0;              // bytes actually mapped (>= size_)
};

}  // namespace sac
