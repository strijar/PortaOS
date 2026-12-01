#pragma once

#include <cstddef>
#include <cstdint>

namespace portaos {

// Read-only FAT16/FAT32 directories. One sector buffer, ASCII long names with 8.3 fallback.
// Supports a superfloppy or the first FAT primary partition in an MBR.
// No disk writes, exFAT, GPT, file execution.
class Fat {
  public:
    using Reader = bool (*)(void *, uint32_t, uint8_t *);
    enum class Error { None,
                       Io,
                       Unsupported,
                       Invalid,
                       Chain,
                       Limit };
    struct Entry {
        char     name[256] {};
        uint32_t size = 0;
        uint32_t cluster = 0;
        bool     directory = false;
    };

    Fat(Reader reader, void *context, uint32_t sectors) noexcept;
    bool mount() noexcept;
    // directory=0 selects the root; otherwise it is a directory start cluster.
    bool  list(uint32_t skip, Entry *entries, size_t capacity, size_t &count, bool &more, uint32_t directory = 0) noexcept;
    Error error() const noexcept {
        return error_;
    }
    const char *error_text() const noexcept;
    bool        fat32() const noexcept {
        return fat32_;
    }

  private:
    bool     load(uint32_t sector) noexcept;
    bool     boot(uint32_t base, uint32_t available) noexcept;
    bool     next(uint32_t &cluster) noexcept;
    bool     fail(Error error) noexcept;
    Reader   reader_;
    void    *context_;
    uint32_t sectors_;
    uint8_t  buffer_[512] {};
    uint32_t fat_ = 0, data_ = 0, root_ = 0, clusters_ = 0, root_entries_ = 0;
    uint8_t  cluster_sectors_ = 0;
    bool     fat32_ = false, mounted_ = false;
    Error    error_ = Error::None;
};

}
