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

#include "app_load.hpp"
#include "system/app_abi.hpp"
#include <cstring>

namespace portaos::app {

namespace {

uint32_t word(const uint8_t *p) noexcept {
    return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}

uint16_t half(const uint8_t *p) noexcept {
    return uint16_t(p[0]) | uint16_t(p[1]) << 8;
}

bool within(uint32_t address, uint32_t size, uint32_t begin, uint32_t end) noexcept {
    return size && address >= begin && address < end && size <= end - address;
}

bool overlaps(uint32_t a, uint32_t n, uint32_t b, uint32_t m) noexcept {
    // Both spans have already passed subtraction-based overflow checks.

    return n && m && a < b + m && b < a + n;
}

bool entry_valid(const Image &image, uint32_t entry, bool dsp) noexcept {
    if (!(entry & 1))
        return false;

    entry &= ~1u;

    for (uint32_t i = 0; i < image.count; ++i) {
        const auto &s = image.segments[i];

        if (bool(s.flags & 2) == dsp && (s.flags & 1) && s.file_size >= 2 &&
            entry >= s.address && entry - s.address <= s.file_size - 2)
            return true;
    }

    return false;
}

bool stack_valid(uint32_t begin, uint32_t end, uint32_t low, uint32_t high) noexcept {
    return !(begin & 7) && !(end & 7) && end > begin && end - begin >= MinimumStack &&
           within(begin, end - begin, low, high);
}

Error launch_valid(const Image &image, uint32_t hot_end) noexcept {
    if (!stack_valid(image.stack_begin, image.stack_end, hot_end, 0x2000c000) &&
        !stack_valid(image.stack_begin, image.stack_end, 0x2000c000, 0x2000e000))
        return Error::Range;

    if (image.dsp_entry) {
        if (image.dsp_entry < 0x10000001 || image.dsp_entry >= 0x10018000 ||
            !stack_valid(image.dsp_stack_begin, image.dsp_stack_end, 0x10080000, 0x1008a000))
            return Error::Range;
    } else if (image.dsp_stack_begin || image.dsp_stack_end)
        return Error::Format;

    for (uint32_t i = 0; i < image.count; ++i) {
        const auto &s = image.segments[i];

        if (overlaps(s.address, s.memory_size, image.stack_begin, image.stack_end - image.stack_begin) ||
            (image.dsp_entry && overlaps(s.address, s.memory_size, image.dsp_stack_begin, image.dsp_stack_end - image.dsp_stack_begin)))
            return Error::Range;

        if ((s.flags & 2) && !image.dsp_entry)
            return Error::Format;
    }

    if (!entry_valid(image, image.entry, false) || (image.dsp_entry && !entry_valid(image, image.dsp_entry, true)))
        return Error::Format;

    return Error::None;
}

}

Error load_elf(Reader read, void *source, uint32_t file_size, uint32_t hot_end, Map map, void *target, Image &image, const uint8_t *build_id) noexcept {
    image = {};

    if (!read || hot_end != 0x20008000)
        return Error::Layout;

    if (!map)
        return Error::Range;

    if (file_size < 52 || file_size > 256 * 1024)
        return Error::Format;

    uint8_t buffer[128];

    if (!read(source, buffer, 52))
        return Error::Io;

    // Fixed-address ARM EABI5 M0 soft-float executable, no dynamic loader.
    // M4 machine/ABI belongs to the independently linked opaque payload.

    if (std::memcmp(buffer, "\177ELF\1\1\1\0\0", 9) || half(buffer + 16) != 2 || half(buffer + 18) != 40 ||
        word(buffer + 20) != 1 || word(buffer + 28) != 52 || word(buffer + 36) != 0x05000200 ||
        half(buffer + 40) != 52 || half(buffer + 42) != 32)
        return Error::Format;

    const uint32_t headers = half(buffer + 44);
    const uint32_t data_begin = 52 + headers * 32;
    Image          candidate;

    candidate.entry = word(buffer + 24);

    if (!headers || headers > MaxSegments + 2 || data_begin > file_size)
        return Error::Format;

    uint32_t note_offset = 0;

    for (uint32_t i = 0; i < headers; ++i) {
        if (!read(source, buffer, 32))
            return Error::Io;

        const uint32_t type = word(buffer), offset = word(buffer + 4), address = word(buffer + 8);
        const uint32_t physical = word(buffer + 12), bytes = word(buffer + 16), memory = word(buffer + 20);
        const uint32_t flags = word(buffer + 24), alignment = word(buffer + 28);

        if (type == 0)
            continue;

        if (type == 0x6474e551 && !bytes && !memory && !(flags & 1))
            continue; // Optional GNU_STACK; actual stacks are in the note.

        if (offset > file_size || bytes > file_size - offset)
            return Error::Format;

        if (type == 4) {
            if (note_offset || bytes != 68 || offset < data_begin)
                return Error::Format;

            note_offset = offset;
            continue;
        }

        if (type != 1 || bytes > memory || address != physical || (flags & ~7u) || !(flags & 4))
            return Error::Format;

        if (!memory)
            continue;

        if (candidate.count == MaxSegments || offset < data_begin ||
            (alignment > 1 && ((alignment & (alignment - 1)) || ((address ^ offset) & (alignment - 1)))))
            return Error::Format;

        const bool dsp = address < 0x20000000;
        const bool allowed = dsp ? (within(address, memory, 0x10000000, 0x10018000) || within(address, memory, 0x10080000, 0x1008a000)) : (within(address, memory, hot_end, 0x2000c000) || within(address, memory, 0x2000c000, 0x2000e000));

        if (!allowed || (address & 3))
            return Error::Range;

        for (uint32_t j = 0; j < candidate.count; ++j) {
            const auto &s = candidate.segments[j];

            if (overlaps(address, memory, s.address, s.memory_size))
                return Error::Range;

            if (address < s.address || overlaps(offset, bytes, s.offset, s.file_size))
                return Error::Format;
        }

        candidate.segments[candidate.count++] = { offset, address, bytes, memory, (flags & 1) | (dsp ? 2u : 0u) };
    }

    if (!note_offset || !candidate.count)
        return Error::Format;

    uint8_t *destinations[MaxSegments] {};

    for (uint32_t i = 0; i < candidate.count; ++i) {
        const auto &s = candidate.segments[i];

        if (overlaps(s.offset, s.file_size, note_offset, 68))
            return Error::Format;
    }

    // All write destinations are checked before the first payload byte is read.
    // The launcher has parked M4; partially loaded bytes never imply execution.

    for (uint32_t i = 0; i < candidate.count; ++i) {
        const auto &s = candidate.segments[i];

        destinations[i] = map(target, s.address, s.memory_size);

        if (!destinations[i])
            return Error::Range;
    }

    uint8_t  note[68] {};
    uint32_t position = data_begin;

    while (position < file_size) {
        const uint32_t count = file_size - position < sizeof(buffer) ? file_size - position : sizeof(buffer);
        const uint32_t end = position + count;

        if (!read(source, buffer, count))
            return Error::Io;

        for (uint32_t i = 0; i <= candidate.count; ++i) {
            const bool     metadata = i == candidate.count;
            const uint32_t offset = metadata ? note_offset : candidate.segments[i].offset;
            const uint32_t size = metadata ? sizeof(note) : candidate.segments[i].file_size;
            const uint32_t start = position > offset ? position : offset;
            const uint32_t stop = end < offset + size ? end : offset + size;
            auto          *destination = metadata ? note : destinations[i];

            if (start < stop)
                std::memcpy(destination + (start - offset), buffer + (start - position), stop - start);
        }

        position = end;
    }

    if (word(note) != 8 || word(note + 4) != 48 || word(note + 8) != 1 ||
        std::memcmp(note + 12, "PortaOS\0", 8) || word(note + 20) != 1)
        return Error::Format;

    const uint8_t zero[20] {};

    if (word(note + 24) != Abi || std::memcmp(note + 28, build_id ? build_id : zero, 20))
        return Error::Layout;

    candidate.stack_begin = word(note + 48);
    candidate.stack_end = word(note + 52);
    candidate.dsp_entry = word(note + 56);
    candidate.dsp_stack_begin = word(note + 60);
    candidate.dsp_stack_end = word(note + 64);

    const Error result = launch_valid(candidate, hot_end);

    if (result != Error::None)
        return result;

    for (uint32_t i = 0; i < candidate.count; ++i) {
        const auto &s = candidate.segments[i];

        std::memset(destinations[i] + s.file_size, 0, s.memory_size - s.file_size);
    }

    image = candidate;
    return Error::None;
}

}
