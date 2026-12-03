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

namespace portaos::app {

constexpr uint32_t Version = 2, MaxSegments = 8, HeaderSize = 52, SegmentSize = 20;

struct Segment {
    uint32_t offset, address, file_size, memory_size, flags;
};

struct Image {
    uint32_t entry = 0, stack_begin = 0, stack_end = 0, count = 0;
    uint32_t dsp_entry = 0, dsp_stack_begin = 0, dsp_stack_end = 0;
    Segment  segments[MaxSegments] {};
};

enum class Error { None,
                   Io,
                   Format,
                   Layout,
                   Range,
                   Checksum,
                   Changed,
                   Memory };

// Exact sequential read: return false for short read or I/O error. No RAM writes.

using Reader = bool (*)(void *, uint8_t *, size_t);

// hot_end/build_id come from the trusted kernel, never from the app file.
// Null build_id means twenty zero bytes, for host fixtures only.

uint32_t layout_id(uint32_t hot_end, const uint8_t *build_id = nullptr) noexcept;
Error    validate(Reader read, void *context, uint32_t file_size, uint32_t hot_end, Image &image, const uint8_t *build_id = nullptr, bool verify_payload = true) noexcept;

}
