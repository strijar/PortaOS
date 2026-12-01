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
