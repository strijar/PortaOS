#include "storage/app_image.hpp"
#include <array>
#include <cassert>
#include <cstring>

namespace {
struct Stream {
    std::array<uint8_t, 76> bytes {};
    size_t                  position = 0, limit = 76;
};

bool read(void *context, uint8_t *out, size_t count) {
    auto &stream = *static_cast<Stream *>(context);

    if (count > stream.limit - stream.position)
        return false;
    std::memcpy(out, stream.bytes.data() + stream.position, count);
    stream.position += count;
    return true;
}

void put(Stream &stream, size_t offset, uint32_t value) {
    for (unsigned i = 0; i < 4; ++i)
        stream.bytes[offset + i] = uint8_t(value >> (i * 8));
}
}

int main() {
    using namespace portaos::app;
    constexpr uint32_t hot = 0x20008000;
    Stream             stream;

    std::memcpy(stream.bytes.data(), "PORTAPP\0", 8);
    put(stream, 8, Version);
    put(stream, 12, layout_id(hot));
    put(stream, 16, 76);
    put(stream, 20, 1);
    put(stream, 24, hot | 1);
    put(stream, 28, 0x2000d000);
    put(stream, 32, 0x2000e000);
    put(stream, 52, 72);
    put(stream, 56, hot);
    put(stream, 60, 4);
    put(stream, 64, 4);
    put(stream, 68, 1);
    for (size_t limit = 0; limit < stream.bytes.size(); ++limit) {
        Image image;
        image.count = 8;
        stream.position = 0;
        stream.limit = limit;
        assert(validate(read, &stream, 76, hot, image) == Error::Io);
        assert(!image.count && !image.entry && !image.segments[0].address);
    }

    Image image;

    stream.position = 0;
    stream.limit = 76;
    assert(validate(read, &stream, 76, hot, image) == Error::Checksum);
    assert(!image.count);
    assert(validate(nullptr, nullptr, 76, hot, image) == Error::Layout);
    assert(validate(read, &stream, 76, hot + 1, image) == Error::Layout);
}
