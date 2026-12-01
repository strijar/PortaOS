#include "storage/app_image.hpp"
#include <array>
#include <cassert>
#include <cstring>

namespace {
struct Stream {
    std::array<uint8_t, 64> bytes {};
    size_t                  position = 0, limit = 64;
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
    constexpr uint32_t hot = 0x100020d8;
    Stream             stream;

    std::memcpy(stream.bytes.data(), "PORTAPP\0", 8);
    put(stream, 8, 1);
    put(stream, 12, layout_id(hot));
    put(stream, 16, 64);
    put(stream, 20, 1);
    put(stream, 24, hot | 1);
    put(stream, 28, 0x10089000);
    put(stream, 32, 0x1008a000);
    put(stream, 40, 60);
    put(stream, 44, hot);
    put(stream, 48, 4);
    put(stream, 52, 4);
    put(stream, 56, 1);
    for (size_t limit = 0; limit < stream.bytes.size(); ++limit) {

        Image image;
        image.count = 8;
        stream.position = 0;
        stream.limit = limit;
        assert(validate(read, &stream, 64, hot, image) == Error::Io);
        assert(!image.count && !image.entry && !image.segments[0].address);
    }

    Image image;

    stream.position = 0;
    stream.limit = 64;
    assert(validate(read, &stream, 64, hot, image) == Error::Checksum);
    assert(!image.count);
    assert(validate(nullptr, nullptr, 64, hot, image) == Error::Layout);
    assert(validate(read, &stream, 64, hot + 1, image) == Error::Layout);
}
