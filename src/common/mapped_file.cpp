#include "common/mapped_file.hpp"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <stdexcept>
#include <string>
#include <utility>

namespace sac {
namespace {

[[noreturn]] void fail(const std::string& what, const std::string& path) {
    throw std::runtime_error(what + " '" + path + "': " + std::strerror(errno));
}

}  // namespace

MappedFile::~MappedFile() {
    if (data_ != nullptr) {
        ::munmap(const_cast<void*>(static_cast<const void*>(data_)), mapped_);
    }
}

MappedFile::MappedFile(MappedFile&& other) noexcept
    : data_(other.data_), size_(other.size_), mapped_(other.mapped_) {
    other.data_ = nullptr;
    other.size_ = 0;
    other.mapped_ = 0;
}

MappedFile& MappedFile::operator=(MappedFile&& other) noexcept {
    if (this != &other) {
        if (data_ != nullptr) {
            ::munmap(const_cast<void*>(static_cast<const void*>(data_)), mapped_);
        }
        data_ = other.data_;
        size_ = other.size_;
        mapped_ = other.mapped_;
        other.data_ = nullptr;
        other.size_ = 0;
        other.mapped_ = 0;
    }
    return *this;
}

MappedFile MappedFile::open(const std::string& path, size_t max_bytes) {
    int fd = ::open(path.c_str(), O_RDONLY);
    if (fd < 0) fail("cannot open", path);

    struct stat st {};
    if (::fstat(fd, &st) != 0) {
        int saved = errno;
        ::close(fd);
        errno = saved;
        fail("cannot stat", path);
    }
    if (!S_ISREG(st.st_mode)) {
        ::close(fd);
        throw std::runtime_error("not a regular file: '" + path + "'");
    }

    const size_t file_size = static_cast<size_t>(st.st_size);

    MappedFile mapping;
    if (file_size == 0) {
        ::close(fd);
        return mapping;  // mmap() rejects a zero length; an empty file is legal here
    }

    // Map only the prefix we intend to look at, so a --prefix run does not
    // pre-fault (and charge us for) the whole file.
    const size_t want = (max_bytes == 0 || max_bytes > file_size) ? file_size : max_bytes;

    void* addr = ::mmap(nullptr, want, PROT_READ, MAP_PRIVATE | MAP_POPULATE, fd, 0);
    int saved = errno;
    ::close(fd);
    if (addr == MAP_FAILED) {
        errno = saved;
        fail("cannot mmap", path);
    }

    mapping.data_ = static_cast<const uint8_t*>(addr);
    mapping.mapped_ = want;
    mapping.size_ = want;
    return mapping;
}

}  // namespace sac
