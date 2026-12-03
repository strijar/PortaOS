/*
 * Copyright (C) 2026 Belousov Oleg aka R1CBU
 *
 * This file is part of PortaOS.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2, or (at your option)
 * any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; see the file COPYING.  If not, write to
 * the Free Software Foundation, Inc., 51 Franklin Street,
 * Boston, MA 02110-1301, USA.
 */

#pragma once

#include <cstddef>
#include <cstdint>

namespace portaos {

// Read-only FAT16/FAT32 directories and sequential files. One sector buffer, ASCII long names with 8.3 fallback.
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

    bool list(uint32_t skip, Entry *entries, size_t capacity, size_t &count, bool &more, uint32_t directory = 0) noexcept;

    // One file per volume; open/mount invalidate the previous cursor.
    // Strict chain validation at open, including EOC after the last cluster.

    bool open(const Entry &entry) noexcept;

    // EOF: true with count=0. On failure count is the valid prefix copied;
    // the cursor is closed. nullptr is allowed only with capacity=0.
    // Media must remain unchanged between open and reads. No seek or writes.

    bool read(void *destination, size_t capacity, size_t &count) noexcept;
    void close() noexcept;

    Error error() const noexcept {
        return error_;
    }

    const char *error_text() const noexcept;

    bool fat32() const noexcept {
        return fat32_;
    }

  private:
    bool load(uint32_t sector) noexcept;
    bool boot(uint32_t base, uint32_t available) noexcept;
    bool next(uint32_t &cluster) noexcept;
    bool fail(Error error) noexcept;

    Reader   reader_;
    void    *context_;
    uint32_t sectors_;
    uint8_t  buffer_[512] {};
    uint32_t buffered_sector_ = 0xffffffff;
    uint32_t fat_ = 0, data_ = 0, root_ = 0, clusters_ = 0, root_entries_ = 0;
    uint8_t  cluster_sectors_ = 0;
    bool     fat32_ = false, mounted_ = false;
    Error    error_ = Error::None;
    uint32_t file_cluster_ = 0, file_remaining_ = 0, file_offset_ = 0;
    bool     file_open_ = false;
};

}
