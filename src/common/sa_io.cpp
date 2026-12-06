#include "common/sa_io.hpp"

#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <utility>

#include "common/hash.hpp"

namespace sac {
namespace {

[[noreturn]] void fail_errno(const std::string& what, const std::string& path) {
    throw std::runtime_error(what + " '" + path + "': " + std::strerror(errno));
}

[[noreturn]] void fail(const std::string& path, const std::string& why) {
    throw std::runtime_error("'" + path + "' is not a usable suffix array file: " + why);
}

std::string hex64(uint64_t v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "0x%016llx", static_cast<unsigned long long>(v));
    return buf;
}

// write(2) can return a short count on a large buffer; loop until done.
void write_all(int fd, const void* buf, size_t n, const std::string& path) {
    const uint8_t* p = static_cast<const uint8_t*>(buf);
    while (n > 0) {
        const ssize_t w = ::write(fd, p, n);
        if (w < 0) {
            if (errno == EINTR) continue;
            fail_errno("cannot write", path);
        }
        p += static_cast<size_t>(w);
        n -= static_cast<size_t>(w);
    }
}

}  // namespace

void write_sa(const std::string& path, const Index* sa, size_t n, uint64_t text_hash) {
    const std::string tmp = path + ".part";

    int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) fail_errno("cannot create", tmp);

    SaHeader h{};
    h.magic = kSaMagic;
    h.version = kSaVersion;
    h.index_bytes = static_cast<uint8_t>(sizeof(Index));
    h.flags = 0;
    h.n = n;
    h.sa_hash = hash_bytes(sa, n * sizeof(Index));
    h.text_hash = text_hash;

    try {
        write_all(fd, &h, sizeof(h), tmp);

        // Chunked so a multi-hundred-megabyte array is not handed to the kernel
        // as one enormous buffer.
        constexpr size_t kChunk = size_t{8} << 20;
        const uint8_t* p = reinterpret_cast<const uint8_t*>(sa);
        size_t left = n * sizeof(Index);
        while (left > 0) {
            const size_t m = left < kChunk ? left : kChunk;
            write_all(fd, p, m, tmp);
            p += m;
            left -= m;
        }
    } catch (...) {
        ::close(fd);
        ::unlink(tmp.c_str());
        throw;
    }

    if (::close(fd) != 0) {
        ::unlink(tmp.c_str());
        fail_errno("cannot close", tmp);
    }
    // Deliberately no fsync: this is a rebuildable cache, and a half-written
    // file surviving a crash is caught by the size and hash checks on open.
    if (::rename(tmp.c_str(), path.c_str()) != 0) {
        ::unlink(tmp.c_str());
        fail_errno("cannot rename into place", path);
    }
}

MappedSa MappedSa::open(const std::string& path, bool verify_hash) {
    MappedSa sa;
    sa.path_ = path;
    sa.map_ = MappedFile::open(path);

    if (sa.map_.size() < kSaHeaderBytes) {
        fail(path, "shorter than the " + std::to_string(kSaHeaderBytes) + "-byte header");
    }
    std::memcpy(&sa.header_, sa.map_.data(), kSaHeaderBytes);
    const SaHeader& h = sa.header_;

    if (h.magic != kSaMagic) {
        fail(path, "bad magic " + hex64(h.magic) + " (expected " + hex64(kSaMagic) + ")");
    }
    if (h.version != kSaVersion) {
        fail(path, "format version " + std::to_string(h.version) + ", this build writes " +
                       std::to_string(kSaVersion));
    }
    if (h.index_bytes != sizeof(Index)) {
        fail(path, std::to_string(h.index_bytes) + "-byte indices, this build uses " +
                       std::to_string(sizeof(Index)) + "-byte");
    }
    if (h.flags != 0) {
        fail(path, "unknown flags " + hex64(h.flags));
    }

    const size_t payload = sa.map_.size() - kSaHeaderBytes;
    const size_t expected = static_cast<size_t>(h.n) * sizeof(Index);
    if (payload != expected) {
        fail(path, "header says " + std::to_string(h.n) + " entries (" +
                       std::to_string(expected) + " bytes) but " + std::to_string(payload) +
                       " bytes follow the header -- truncated or corrupt");
    }

    sa.data_ = h.n == 0 ? nullptr
                        : reinterpret_cast<const Index*>(sa.map_.data() + kSaHeaderBytes);

    if (verify_hash) {
        const uint64_t actual = hash_bytes(sa.data_, expected);
        if (actual != h.sa_hash) {
            fail(path, "entry hash mismatch: header " + hex64(h.sa_hash) + ", computed " +
                           hex64(actual) + " -- the file is corrupt");
        }
    }
    return sa;
}

void MappedSa::require_text_hash(uint64_t text_hash, const std::string& text_label) const {
    if (header_.text_hash != text_hash) {
        throw std::runtime_error("'" + path_ + "' was not built from '" + text_label +
                                 "': file records text hash " + hex64(header_.text_hash) +
                                 ", that text hashes to " + hex64(text_hash));
    }
}

}  // namespace sac
