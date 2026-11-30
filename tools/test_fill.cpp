#include "draw/draw.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>

namespace {

unsigned width_calls = 0;

}

extern "C" int32_t __real__ZNK5lacon4Area5widthEv(const lacon::Area *) noexcept;

extern "C" int32_t __wrap__ZNK5lacon4Area5widthEv(const lacon::Area *area) noexcept {
    ++width_calls;
    return __real__ZNK5lacon4Area5widthEv(area);
}

int main() {
    constexpr unsigned width = 64, height = 16, stride = width * 2 + 8;
    uint8_t            memory[stride * height];
    lacon::DrawBuffer  buffer;

    std::memset(memory, 0xa5, sizeof(memory));
    assert(buffer.attach(memory, sizeof(memory), width, height, lacon::ColorFormat::RGB565, stride));

    lacon::Layer          layer(buffer);
    lacon::FillDescriptor fill;

    fill.color = lacon::Color::hex(0x123456);
    fill.opacity = 255;
    assert(layer.fill({ 0, 0, int32_t(width - 1), int32_t(height - 1) }, fill));

    width_calls = 0;
    assert(lacon::render_software(layer));
    std::printf("solid fill: %u width() calls for %u pixels\n", width_calls, width * height);
    std::fflush(stdout);
    assert(width_calls <= 32); // Geometry queries must not scale with pixel count.

    for (unsigned y = 0; y < height; ++y) {
        for (unsigned x = 0; x < width; ++x) {
            uint16_t value;

            std::memcpy(&value, memory + y * stride + x * 2, 2);
            assert(value == fill.color.to_rgb565());
        }

        for (unsigned x = width * 2; x < stride; ++x)
            assert(memory[y * stride + x] == 0xa5);
    }
}
