#include "system/input_screen.hpp"
#include "system/controls_keyboard.hpp"
#include "system/render_profile.hpp"
#include <initializer_list>
#include "display/display.hpp"
#include "fonts/fonts.hpp"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>

namespace portaos {

[[noreturn]] void stop(uint32_t) noexcept {
    std::abort();
}

}

class Sink : public lacon::DisplayOutput {
  public:
    uint64_t pixels = 0;

    bool flush(const lacon::Area &area, const lacon::DrawBuffer &, lacon::Point) noexcept override {
        pixels += area.pixel_count();
        return true;
    }
};

int main(int argc, char **argv) {
    const unsigned            iterations = argc > 1 ? unsigned(std::strtoul(argv[1], nullptr, 10)) : 2000;
    lacon::Font               font(portaos::jetbrains_16);
    lacon::Font               small(portaos::jetbrains_12);
    lacon::Object             root;
    lacon::Group              group;
    portaos::InputScreen      screen;
    portaos::ControlsKeyboard keyboard(group);
    uint8_t                   pixels[240 * 8 * 2];
    lacon::DrawBuffer         buffer;
    Sink                      output;

    assert(iterations && font.valid() && keyboard.valid());
    assert(root.set_size(240, 320));
    assert(root.set_local_style(lacon::StyleProperty::BgColor, lacon::Color::hex(0x102030)));
    assert(root.set_local_style(lacon::StyleProperty::BgOpacity, 255));
    assert(buffer.attach(pixels, sizeof(pixels), 240, 8, lacon::ColorFormat::RGB565));
    assert(screen.init(root, font, small, group));

    lacon::Display display(root, buffer, output, { 240, 320 });

    assert(display.refresh());
    output.pixels = 0;
    render_profile = {};

    lacon::Glyph outside;

    assert(font.glyph('S', 0, outside, true));
    assert(render_profile.decode == 0); // Only rasterization inside software is timed.

    const auto start = std::chrono::steady_clock::now();
    uint64_t   software = 0, decode = 0, fill = 0, glyph = 0, layout = 0, refresh = 0;

    for (unsigned i = 0; i < iterations; ++i) {
        for (int8_t down : { int8_t(1), int8_t(0) }) {
            assert(keyboard.feed({ 4, down }));
            render_profile = {};

            const auto refresh_start = std::chrono::steady_clock::now();

            assert(display.refresh());

            const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - refresh_start).count();

            refresh += uint64_t(elapsed);
            software += render_profile.software;
            decode += render_profile.decode;
            fill += render_profile.fill;
            glyph += render_profile.glyph;
            layout += render_profile.layout;
            assert(uint64_t(render_profile.decode) + render_profile.fill + render_profile.glyph <= render_profile.software);
            assert(uint64_t(render_profile.software) + render_profile.layout <= uint64_t(elapsed));
        }
    }

    const auto us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count();

    std::printf("Select %u press/release pairs: %lld us, %llu pixels (host software only)\n", iterations, static_cast<long long>(us), static_cast<unsigned long long>(output.pixels));
    std::printf("software/decode/fill/glyph: %llu/%llu/%llu/%llu us\n", static_cast<unsigned long long>(software / 1000), static_cast<unsigned long long>(decode / 1000), static_cast<unsigned long long>(fill / 1000), static_cast<unsigned long long>(glyph / 1000));
    std::printf("refresh/layout/preparation: %llu/%llu/%llu us\n", static_cast<unsigned long long>(refresh / 1000), static_cast<unsigned long long>(layout / 1000), static_cast<unsigned long long>((refresh - software - layout) / 1000));
    assert(decode && fill && glyph && layout); // Verifies that all linker wrappers were reached.
}
