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

// Read-only FAT layout implementation. Format references: Microsoft FAT spec;
// local Mayhem FatFs R0.12c ff.c BPB offsets/get_fat/find_volume (no code copied).

#include "fat.hpp"
#include <cstring>

namespace portaos {

namespace {

uint16_t u16(const uint8_t *p) noexcept {
    return uint16_t(p[0]) | uint16_t(p[1]) << 8;
}

uint32_t u32(const uint8_t *p) noexcept {
    return uint32_t(u16(p)) | uint32_t(u16(p + 2)) << 16;
}

bool signature(const uint8_t *p) noexcept {
    return p[510] == 0x55 && p[511] == 0xaa;
}

// FAT LFN layout reference: Mayhem FatFs pick_lfn/dir_read/sum_sfn.
// Independent read-only implementation; non-ASCII names use their short alias.

class LongName {
  public:
    void reset() noexcept {
        expected_ = 255;
    }

    void part(const uint8_t *p) noexcept {
        const unsigned ordinal = p[0] & 31;

        if (!ordinal || ordinal > 20 || (p[0] & 0xa0) || p[12] || u16(p + 26)) {
            reset();
            return;
        }

        if (p[0] & 0x40) {
            expected_ = ordinal;
            units_ = ordinal * 13;
            checksum_ = p[13];
        }

        if (ordinal != expected_ || p[13] != checksum_) {
            reset();
            return;
        }

        constexpr uint8_t offsets[] = { 1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30 };

        for (unsigned i = 0; i < 13; ++i)
            text_[(ordinal - 1) * 13 + i] = u16(p + offsets[i]);
        --expected_;
    }

    bool copy(const uint8_t *short_name, char *out) const noexcept {
        if (expected_)
            return false;

        uint8_t checksum = 0;

        for (unsigned i = 0; i < 11; ++i)
            checksum = uint8_t((checksum >> 1) | (checksum << 7)) + short_name[i];

        if (checksum != checksum_)
            return false;

        unsigned length = 0;
        bool     ended = false;

        for (unsigned i = 0; i < units_; ++i) {
            const uint16_t c = text_[i];

            if (ended) {
                if (c != 0xffff)
                    return false;
            } else if (!c) {
                // A terminator belongs only to the last part.

                if (i < units_ - 13)
                    return false;

                ended = true;
            } else {
                if (length == 255 || c < 32 || c >= 127 || std::strchr("\"*/:<>?\\|", int(c)))
                    return false;
                ++length;
            }
        }

        if (!length)
            return false;

        for (unsigned i = 0; i < length; ++i)
            out[i] = char(text_[i]);

        out[length] = 0;
        return true;
    }

  private:
    uint16_t text_[260];
    unsigned units_ = 0;
    uint8_t  expected_ = 255, checksum_ = 0;
};

}

Fat::Fat(Reader reader, void *context, uint32_t sectors) noexcept
    : reader_(reader), context_(context), sectors_(sectors) {
}

bool Fat::fail(Error error) noexcept {
    error_ = error;
    return false;
}

bool Fat::load(uint32_t sector) noexcept {
    if (sector >= sectors_)
        return fail(Error::Invalid);

    if (sector == buffered_sector_)
        return true;

    // Reuse the existing sector buffer for small sequential reads and FAT walks.
    // Invalidate before I/O: a failed read may partially overwrite the buffer.
    buffered_sector_ = 0xffffffff;

    if (!reader_ || !reader_(context_, sector, buffer_))
        return fail(Error::Io);

    buffered_sector_ = sector;
    return true;
}

bool Fat::boot(uint32_t base, uint32_t available) noexcept {
    if (!load(base))
        return false;

    if (!signature(buffer_) || u16(buffer_ + 11) != 512)
        return fail(Error::Unsupported);

    const uint32_t spc = buffer_[13], reserved = u16(buffer_ + 14), fats = buffer_[16];
    const uint32_t roots = u16(buffer_ + 17);
    const uint32_t total = u16(buffer_ + 19) ? u16(buffer_ + 19) : u32(buffer_ + 32);
    const uint32_t fat16_size = u16(buffer_ + 22);
    const uint32_t fat_size = fat16_size ? fat16_size : u32(buffer_ + 36);
    const uint32_t root_sectors = (roots * 32 + 511) / 512;
    const uint64_t overhead = uint64_t(reserved) + uint64_t(fats) * fat_size + root_sectors;

    if (!spc || spc > 128 || (spc & (spc - 1)) || !reserved || !fats || fats > 2 ||
        !fat_size || total > available || uint64_t(base) + total > sectors_ || overhead >= total)
        return fail(Error::Invalid);

    clusters_ = (total - uint32_t(overhead)) / spc;

    if (clusters_ < 4085)
        return fail(Error::Unsupported); // FAT12 is outside this iteration.

    fat32_ = clusters_ >= 65525;

    if (clusters_ >= 0x0ffffff5u || uint64_t(clusters_ + 2) * (fat32_ ? 4 : 2) > uint64_t(fat_size) * 512)
        return fail(Error::Invalid);

    if (fat32_ ? (roots || fat16_size || u16(buffer_ + 42)) : (!roots || !fat16_size))
        return fail(Error::Invalid);

    uint32_t active = 0;

    if (fat32_ && (u16(buffer_ + 40) & 0x80)) {
        active = buffer_[40] & 15;
        if (active >= fats)
            return fail(Error::Invalid);
    }

    root_ = fat32_ ? u32(buffer_ + 44) : base + reserved + fats * fat_size;

    if (fat32_ && (root_ < 2 || root_ >= clusters_ + 2))
        return fail(Error::Invalid);

    fat_ = base + reserved + active * fat_size;
    data_ = base + uint32_t(overhead);
    cluster_sectors_ = uint8_t(spc);
    root_entries_ = roots;
    mounted_ = true;

    return true;
}

bool Fat::mount() noexcept {
    close();
    mounted_ = false;
    error_ = Error::None;

    if (!load(0))
        return false;

    if (!signature(buffer_))
        return fail(Error::Unsupported);

    // A boot sector requires both a valid jump and 512-byte BPB sector size.

    if ((buffer_[0] == 0xeb || buffer_[0] == 0xe9) && u16(buffer_ + 11) == 512)
        return boot(0, sectors_);

    for (unsigned i = 0; i < 4; ++i) {
        const uint8_t *p = buffer_ + 446 + i * 16;
        const uint8_t  type = p[4];
        const uint32_t base = u32(p + 8), length = u32(p + 12);

        if (type != 4 && type != 6 && type != 0x0e && type != 0x0b && type != 0x0c)
            continue;

        if (!base || !length || uint64_t(base) + length > sectors_)
            return fail(Error::Invalid);
        return boot(base, length);
    }

    return fail(Error::Unsupported);
}

bool Fat::next(uint32_t &cluster) noexcept {
    const uint32_t width = fat32_ ? 4 : 2;
    const uint32_t offset = cluster * width;

    if (!load(fat_ + offset / 512))
        return false;

    const uint32_t value = fat32_ ? u32(buffer_ + offset % 512) & 0x0fffffff : u16(buffer_ + offset % 512);

    if (value >= (fat32_ ? 0x0ffffff8u : 0xfff8u)) {
        cluster = 0;
        return true;
    }

    if (value < 2 || value >= clusters_ + 2 || value >= (fat32_ ? 0x0ffffff0u : 0xfff0u))
        return fail(Error::Chain);

    cluster = value;
    return true;
}

bool Fat::list(uint32_t skip, Entry *entries, size_t capacity, size_t &count, bool &more, uint32_t directory) noexcept {
    buffered_sector_ = 0xffffffff; // Rescan must observe the current directory.
    count = 0;
    more = false;
    error_ = Error::None;

    if (!mounted_ || !entries || !capacity)
        return fail(Error::Invalid);

    const bool fixed_root = !fat32_ && !directory;
    uint32_t   cluster = directory ? directory : root_, seen = 0, visited = 0;

    if (!fixed_root && (cluster < 2 || cluster >= clusters_ + 2))
        return fail(Error::Chain);

    uint32_t examined = 0;
    LongName long_name;

    for (;;) {
        const uint32_t start = !fixed_root ? data_ + (cluster - 2) * cluster_sectors_ : root_;
        const uint32_t length = !fixed_root ? cluster_sectors_ : (root_entries_ + 15) / 16;

        for (uint32_t sector = 0; sector < length; ++sector) {
            if (!load(start + sector))
                return false;

            for (unsigned offset = 0; offset < 512; offset += 32) {
                if (fixed_root && examined >= root_entries_)
                    return true;

                if (++examined > 4096)
                    return fail(Error::Limit); // Also bounds cyclic FAT chains and I/O time.

                const uint8_t *p = buffer_ + offset;

                if (!p[0])
                    return true;

                if (p[0] == 0xe5) {
                    long_name.reset();
                    continue;
                }

                if (p[11] == 15) {
                    long_name.part(p);
                    continue;
                }

                if (p[0] == '.' || (p[11] & 8) || seen++ < skip) {
                    long_name.reset();
                    continue;
                }

                if (count == capacity) {
                    more = true;
                    return true;
                }

                Entry   &entry = entries[count++];
                unsigned out = 0;

                entry = {};

                for (unsigned i = 0; i < 11; ++i) {
                    if (p[i] == ' ')
                        continue;

                    if (i == 8)
                        entry.name[out++] = '.';

                    uint8_t c = p[i];

                    if (c >= 'A' && c <= 'Z' && (p[12] & (i < 8 ? 8 : 16)))
                        c += 'a' - 'A';

                    entry.name[out++] = c >= 32 && c < 127 ? char(c) : '?';
                }

                long_name.copy(p, entry.name);
                long_name.reset();
                entry.size = u32(p + 28);
                entry.cluster = u16(p + 26) | (fat32_ ? (uint32_t(u16(p + 20)) << 16) & 0x0fffffff : 0);
                entry.directory = (p[11] & 16) != 0;
            }
        }

        if (fixed_root)
            return true;

        if (++visited > clusters_)
            return fail(Error::Chain);

        if (!next(cluster))
            return false;

        if (!cluster)
            return true;
    }
}

void Fat::close() noexcept {
    buffered_sector_ = 0xffffffff; // Includes reopen and mount; do not retain stale sectors.
    file_open_ = false;
    file_cluster_ = file_remaining_ = file_offset_ = 0;
}

bool Fat::open(const Entry &entry) noexcept {
    close();
    error_ = Error::None;

    if (!mounted_ || entry.directory)
        return fail(Error::Invalid);

    const uint32_t bytes = uint32_t(cluster_sectors_) * 512;
    const uint32_t required = entry.size ? (entry.size - 1) / bytes + 1 : 0;
    uint32_t       cluster = entry.cluster;

    if (required > clusters_ || (!required && cluster))
        return fail(Error::Chain);

    // Walking exactly the required number and requiring EOC also rejects cycles
    // without retaining a cluster list. No data bytes are exposed before this.

    for (uint32_t i = 0; i < required; ++i) {
        if (cluster < 2 || cluster >= clusters_ + 2 ||
            cluster >= (fat32_ ? 0x0ffffff0u : 0xfff0u))
            return fail(Error::Chain);

        if (!next(cluster))
            return false;
    }

    if (cluster)
        return fail(Error::Chain);

    file_cluster_ = entry.cluster;
    file_remaining_ = entry.size;
    file_open_ = true;

    return true;
}

bool Fat::read(void *destination, size_t capacity, size_t &count) noexcept {
    count = 0;
    error_ = Error::None;

    if (!file_open_ || (!destination && capacity)) {
        close();
        return fail(Error::Invalid);
    }

    auto          *out = static_cast<uint8_t *>(destination);
    const uint32_t bytes = uint32_t(cluster_sectors_) * 512;

    while (count < capacity && file_remaining_) {
        if (file_offset_ == bytes) {
            if (!next(file_cluster_)) {
                close();
                return false;
            }

            if (!file_cluster_) {
                close();
                return fail(Error::Chain);
            }

            file_offset_ = 0;
        }

        const uint32_t sector = data_ + (file_cluster_ - 2) * cluster_sectors_ + file_offset_ / 512;
        const uint32_t offset = file_offset_ % 512;
        size_t         length = 512 - offset;

        if (length > capacity - count)
            length = capacity - count;

        if (length > file_remaining_)
            length = file_remaining_;

        if (!load(sector)) {
            close();
            return false;
        }

        std::memcpy(out + count, buffer_ + offset, length);
        count += length;
        file_offset_ += length;
        file_remaining_ -= length;
    }

    return true;
}

const char *Fat::error_text() const noexcept {
    switch (error_) {
        case Error::None:
            return "Ready";

        case Error::Io:
            return "SD read failed";

        case Error::Unsupported:
            return "Need FAT16 / FAT32";

        case Error::Invalid:
            return "Invalid FAT volume";

        case Error::Chain:
            return "Invalid FAT chain";

        case Error::Limit:
            return "Directory too large";
    }
    return "FAT error";
}

}
