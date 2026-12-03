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

#include "app_image.hpp"
#include "system/app_abi.hpp"
#include <cstring>

namespace portaos::app {

namespace {

uint32_t word(const uint8_t *p) noexcept {
    return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}

uint32_t crc(uint32_t state, const uint8_t *p, size_t size) noexcept {
    while (size--) {
        state ^= *p++;
        for (unsigned bit = 0; bit < 8; ++bit)
            state = (state >> 1) ^ (0xedb88320u & (0u - (state & 1)));
    }

    return state;
}

bool range(uint32_t address, uint32_t size, uint32_t hot_end, bool dsp = false) noexcept {
    if (dsp)
        return size && ((address >= 0x10000000 && address < 0x10018000 && size <= 0x10018000 - address) ||
                        (address >= 0x10080000 && address < 0x1008a000 && size <= 0x1008a000 - address));

    const uint32_t starts[] = { hot_end, 0x2000c000 };
    const uint32_t ends[] = { 0x2000c000, 0x2000e000 };

    for (unsigned i = 0; i < 2; ++i)
        if (address >= starts[i] && address < ends[i] && size && size <= ends[i] - address)
            return true;

    return false;
}

bool overlaps(uint32_t a, uint32_t n, uint32_t b, uint32_t m) noexcept {
    // Called only after both ranges were checked, so addition cannot overflow.

    return a < b + m && b < a + n;
}
}

uint32_t layout_id(uint32_t hot_end, const uint8_t *build_id) noexcept {
    // Format policy, C++ ABI, bank boundaries and exact kernel build.

    const uint32_t words[] = { Version, Abi, hot_end, 0x2000c000, 0x2000c000, 0x2000e000, 0xc20, 0x10000000, 0x10018000, 0x10080000, 0x1008a000 };
    uint32_t       state = 0xffffffff;

    for (uint32_t value : words) {
        const uint8_t bytes[] = { uint8_t(value), uint8_t(value >> 8), uint8_t(value >> 16), uint8_t(value >> 24) };

        state = crc(state, bytes, sizeof(bytes));
    }

    const uint8_t zero[20] {};

    state = crc(state, build_id ? build_id : zero, sizeof(zero));

    return ~state;
}

Error validate(Reader read, void *context, uint32_t file_size, uint32_t hot_end, Image &image, const uint8_t *build_id, bool verify_payload) noexcept {
    image = {};

    if (!read || hot_end != 0x20008000 || (hot_end & 7))
        return Error::Layout;

    if (file_size < HeaderSize || file_size > 200 * 1024 + HeaderSize + MaxSegments * SegmentSize)
        return Error::Format;

    uint8_t buffer[128];

    if (!read(context, buffer, HeaderSize))
        return Error::Io;

    if (std::memcmp(buffer, "PORTAPP\0", 8) || word(buffer + 8) != Version || word(buffer + 16) != file_size)
        return Error::Format;

    if (word(buffer + 12) != layout_id(hot_end, build_id))
        return Error::Layout;

    Image candidate;

    candidate.count = word(buffer + 20);
    candidate.entry = word(buffer + 24);
    candidate.stack_begin = word(buffer + 28);
    candidate.stack_end = word(buffer + 32);

    candidate.dsp_entry = word(buffer + 40);
    candidate.dsp_stack_begin = word(buffer + 44);
    candidate.dsp_stack_end = word(buffer + 48);

    const uint32_t expected = word(buffer + 36);

    std::memset(buffer + 36, 0, 4);

    uint32_t state = crc(0xffffffff, buffer, HeaderSize);

    if (!candidate.count || candidate.count > MaxSegments ||
        HeaderSize + candidate.count * SegmentSize > file_size)
        return Error::Format;

    if ((candidate.stack_begin & 7) || (candidate.stack_end & 7) ||
        candidate.stack_end <= candidate.stack_begin ||
        candidate.stack_end - candidate.stack_begin < MinimumStack ||
        !range(candidate.stack_begin, candidate.stack_end - candidate.stack_begin, hot_end))
        return Error::Range;

    if (candidate.dsp_entry) {
        if (candidate.dsp_entry < 0x10000001 || candidate.dsp_entry >= 0x10018000 ||
            candidate.dsp_stack_begin < 0x10080000 || candidate.dsp_stack_end > 0x1008a000 ||
            (candidate.dsp_stack_begin & 7) || (candidate.dsp_stack_end & 7) ||
            candidate.dsp_stack_end <= candidate.dsp_stack_begin ||
            candidate.dsp_stack_end - candidate.dsp_stack_begin < MinimumStack ||
            !range(candidate.dsp_stack_begin, candidate.dsp_stack_end - candidate.dsp_stack_begin, hot_end, true))
            return Error::Range;
    } else if (candidate.dsp_stack_begin || candidate.dsp_stack_end)
        return Error::Format;

    uint32_t position = HeaderSize + candidate.count * SegmentSize;
    bool     entry_valid = false, dsp_entry_valid = false;

    for (uint32_t i = 0; i < candidate.count; ++i) {
        if (!read(context, buffer, SegmentSize))
            return Error::Io;

        state = crc(state, buffer, SegmentSize);

        auto &segment = candidate.segments[i];

        segment = { word(buffer), word(buffer + 4), word(buffer + 8), word(buffer + 12), word(buffer + 16) };

        if (segment.offset != position || segment.file_size > file_size - position ||
            segment.file_size > segment.memory_size || segment.flags > 3)
            return Error::Format;

        if ((segment.address & 3) || !range(segment.address, segment.memory_size, hot_end, (segment.flags & 2) != 0) ||
            overlaps(segment.address, segment.memory_size, candidate.stack_begin, candidate.stack_end - candidate.stack_begin) ||
            (candidate.dsp_entry && overlaps(segment.address, segment.memory_size, candidate.dsp_stack_begin, candidate.dsp_stack_end - candidate.dsp_stack_begin)))
            return Error::Range;

        for (uint32_t j = 0; j < i; ++j)
            if (overlaps(segment.address, segment.memory_size, candidate.segments[j].address, candidate.segments[j].memory_size))
                return Error::Range;

        const bool     dsp = (segment.flags & 2) != 0;
        const uint32_t tagged_entry = dsp ? candidate.dsp_entry : candidate.entry;
        const uint32_t entry = tagged_entry & ~1u;

        if (dsp && !candidate.dsp_entry)
            return Error::Format;

        if ((segment.flags & 1) && (tagged_entry & 1) && segment.file_size >= 2 &&
            entry >= segment.address && entry - segment.address <= segment.file_size - 2)
            (dsp ? dsp_entry_valid : entry_valid) = true;

        position += segment.file_size;
    }

    if (position != file_size || !entry_valid || (candidate.dsp_entry && !dsp_entry_valid))
        return Error::Format;

    if (!verify_payload) {
        image = candidate;
        return Error::None;
    }

    position = HeaderSize + candidate.count * SegmentSize;

    while (position < file_size) {
        const size_t count = file_size - position < sizeof(buffer) ? file_size - position : sizeof(buffer);

        if (!read(context, buffer, count))
            return Error::Io;

        state = crc(state, buffer, count);
        position += count;
    }

    if (~state != expected)
        return Error::Checksum;

    image = candidate;
    return Error::None;
}
}
