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

bool range(uint32_t address, uint32_t size, uint32_t hot_end) noexcept {
    const uint32_t starts[] = { hot_end, 0x10080000, 0x20008000, 0x2000c000 };
    const uint32_t ends[] = { 0x10018000, 0x1008a000, 0x2000c000, 0x20010000 };

    for (unsigned i = 0; i < 4; ++i)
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

    const uint32_t words[] = { Version, Abi, hot_end, 0x10018000, 0x10080000, 0x1008a000, 0x20008000, 0x2000c000, 0x2000c000, 0x20010000 };
    uint32_t       state = 0xffffffff;

    for (uint32_t value : words) {
        const uint8_t bytes[] = { uint8_t(value), uint8_t(value >> 8), uint8_t(value >> 16), uint8_t(value >> 24) };

        state = crc(state, bytes, sizeof(bytes));
    }

    const uint8_t zero[20] {};

    state = crc(state, build_id ? build_id : zero, sizeof(zero));

    return ~state;
}

Error validate(Reader read, void *context, uint32_t file_size, uint32_t hot_end, Image &image, const uint8_t *build_id) noexcept {
    image = {};

    if (!read || hot_end < 0x10000000 || hot_end >= 0x10018000 || (hot_end & 7))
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

    uint32_t position = HeaderSize + candidate.count * SegmentSize;
    bool     entry_valid = false;

    for (uint32_t i = 0; i < candidate.count; ++i) {
        if (!read(context, buffer, SegmentSize))
            return Error::Io;

        state = crc(state, buffer, SegmentSize);

        auto &segment = candidate.segments[i];

        segment = { word(buffer), word(buffer + 4), word(buffer + 8), word(buffer + 12), word(buffer + 16) };

        if (segment.offset != position || segment.file_size > file_size - position ||
            segment.file_size > segment.memory_size || segment.flags > 1)
            return Error::Format;

        if ((segment.address & 3) || !range(segment.address, segment.memory_size, hot_end) ||
            overlaps(segment.address, segment.memory_size, candidate.stack_begin, candidate.stack_end - candidate.stack_begin))
            return Error::Range;

        for (uint32_t j = 0; j < i; ++j)
            if (overlaps(segment.address, segment.memory_size, candidate.segments[j].address, candidate.segments[j].memory_size))
                return Error::Range;

        const uint32_t entry = candidate.entry & ~1u;

        if (segment.flags == 1 && (candidate.entry & 1) && segment.file_size >= 2 &&
            entry >= segment.address && entry - segment.address <= segment.file_size - 2)
            entry_valid = true;

        position += segment.file_size;
    }

    if (position != file_size || !entry_valid)
        return Error::Format;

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
