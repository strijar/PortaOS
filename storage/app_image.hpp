#pragma once

#include <cstddef>
#include <cstdint>

namespace portaos::app {

constexpr uint32_t Version = 1, MaxSegments = 8, HeaderSize = 40, SegmentSize = 20;

struct Segment {
    uint32_t offset, address, file_size, memory_size, flags;
};

struct Image {
    uint32_t entry = 0, stack_begin = 0, stack_end = 0, count = 0;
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

// hot_end comes from the trusted firmware ELF, never from the app file.

uint32_t layout_id(uint32_t hot_end) noexcept;
Error    validate(Reader read, void *context, uint32_t file_size, uint32_t hot_end, Image &image) noexcept;

}
