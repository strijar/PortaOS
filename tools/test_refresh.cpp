#include "system/input_screen.hpp"
#include "system/controls_keyboard.hpp"
#include "display/display.hpp"
#include "fonts/fonts.hpp"
#include <cassert>
#include <cstdlib>
#include <cstdio>
#include <array>
#include <cstring>

namespace portaos {

[[noreturn]] void stop(uint32_t) noexcept {
    std::abort();
}

}

class Counter : public lacon::DisplayOutput {
  public:
    unsigned                        pixels = 0;
    unsigned                        flushes = 0;
    std::array<uint16_t, 240 * 320> image {};
    uint32_t                        digest = 2166136261u;

    bool flush(const lacon::Area &area, const lacon::DrawBuffer &buffer, lacon::Point origin) noexcept override {
        assert(area.x1 >= 0 && area.y1 >= 0 && area.x2 < 240 && area.y2 < 320);

        for (int y = area.y1; y <= area.y2; ++y)
            std::memcpy(&image[y * 240 + area.x1], buffer.pixel(area.x1 - origin.x, y - origin.y), area.width() * 2);

        pixels += area.pixel_count();
        ++flushes;
        return true;
    }
};

void compare_full(lacon::Display &display, Counter &output) {
    const auto partial = output.image;

    display.invalidate();
    assert(display.refresh());
    assert(output.image == partial);

    for (uint16_t pixel : output.image) {
        output.digest = (output.digest ^ uint8_t(pixel)) * 16777619u;
        output.digest = (output.digest ^ uint8_t(pixel >> 8)) * 16777619u;
    }

    output.pixels = output.flushes = 0;
}

int main() {
    lacon::Font               font(portaos::jetbrains_16);
    lacon::Font               small(portaos::jetbrains_12);
    lacon::Object             root;
    lacon::Group              group;
    portaos::InputScreen      screen;
    portaos::ControlsKeyboard keyboard(group);
    uint8_t                   pixels[240 * 8 * 2];
    lacon::DrawBuffer         buffer;
    Counter                   output;

#if PORTAOS_XIP
    // Probe register lines and microsecond results must fit without wrapping.
    for (const char *text : { "SPIFI cache", "L AAAAAAAA", "T AAAAAAAA", "M AAAAAAAA", "C 999999 us", "U 999999 us", "Data: DIFFER", "4096 x 32 bit" }) {
        lacon::TextDescriptor descriptor;
        lacon::Size           size;

        descriptor.font = &font;
        descriptor.text = text;
        descriptor.wrap = false;
        assert(lacon::measure_text(descriptor, 224, size) && size.width <= 224);
    }
#endif

    assert(root.set_size(240, 320));
    assert(root.set_local_style(lacon::StyleProperty::BgColor, lacon::Color::hex(0x102030)));
    assert(root.set_local_style(lacon::StyleProperty::BgOpacity, 255));
    assert(buffer.attach(pixels, sizeof(pixels), 240, 8, lacon::ColorFormat::RGB565));
    assert(screen.init(root, font, small, group));

    lacon::Display display(root, buffer, output, { 240, 320 });

    assert(display.refresh());
    output.pixels = output.flushes = 0;
    screen.turn(1);
    assert(keyboard.feed({ 5, 1 }));
    assert(display.refresh());
    std::printf("one turn: %u pixels, %u flushes\n", output.pixels, output.flushes);
    std::fflush(stdout);
    assert(output.pixels <= (216 + 116) * 36);
    compare_full(display, output);

    output.pixels = output.flushes = 0;
    screen.turn(1);
    assert(keyboard.feed({ 5, 1 }));
    assert(display.refresh());
    std::printf("same direction: %u pixels, %u flushes\n", output.pixels, output.flushes);
    std::fflush(stdout);
    assert(output.pixels <= 116 * 36); // Only the number changed.
    compare_full(display, output);

    for (int i = 0; i < 12; ++i) {
        screen.turn(1);
        assert(keyboard.feed({ 5, 1 }));
        assert(display.refresh());
        assert(output.pixels <= 116 * 36);
        compare_full(display, output);
    }

    for (int i = 0; i < 18; ++i) {
        screen.turn(-1);
        assert(keyboard.feed({ 5, -1 }));
        assert(display.refresh());
        assert(output.pixels <= (i == 0 ? 216 + 116 : 116) * 36u);
        compare_full(display, output); // Shrinking numbers and negative sign leave no stale pixels.
    }

    assert(keyboard.feed({ 4, 1 }) && display.refresh());
    std::printf("Select down: %u pixels, %u flushes\n", output.pixels, output.flushes);
    assert(output.pixels <= (216 + 116) * 36 + 224 * 48);
    compare_full(display, output);
    assert(keyboard.feed({ 4, 0 }) && display.refresh());
    std::printf("Select up: %u pixels, %u flushes\n", output.pixels, output.flushes);
    assert(output.pixels <= 2 * 116 * 36 + 224 * 48);
    compare_full(display, output);
    assert(display.refresh() && output.pixels == 0);

    const RenderProfile sample { portaos::core_mhz * 1000 * 20, portaos::core_mhz * 1000 * 12, portaos::core_mhz * 1000 * 5, portaos::core_mhz * 1000 * 2, portaos::core_mhz * 1000 * 4 };

#if PORTAOS_XIP
    screen.timing(portaos::core_mhz * 1000 * 1035, portaos::core_mhz * 1000 * 5, sample);
#else
    screen.timing(portaos::core_mhz * 1000 * 35, portaos::core_mhz * 1000 * 5, sample);
#endif

    assert(display.refresh() && output.pixels == 2 * 216 * 36);
    compare_full(display, output);

    bool found_timing = false;
    bool found_detail = false;

    for (auto *child = root.first_child(); child; child = child->next_sibling()) {
        if (child->position().y == 0) {
#if PORTAOS_XIP
            assert(std::strcmp(static_cast<lacon::Label *>(child)->text(), "S20 O1010 F5") == 0);
#else
            assert(std::strcmp(static_cast<lacon::Label *>(child)->text(), "S20 O10 F5") == 0);
#endif
            found_timing = true;
        } else if (child->position().y == 36) {
#if PORTAOS_XIP
            assert(std::strcmp(static_cast<lacon::Label *>(child)->text(), "D12 L4 P1006") == 0);
#else
            assert(std::strcmp(static_cast<lacon::Label *>(child)->text(), "D12 L4 P6000") == 0);
#endif

            lacon::TextDescriptor descriptor;
            lacon::Size           size;

            descriptor.font = &font;
            descriptor.text = static_cast<lacon::Label *>(child)->text();
            descriptor.wrap = false;
            assert(lacon::measure_text(descriptor, 216, size) && size.width <= 216);
            descriptor.text = "D12 L4 P9999";
            assert(lacon::measure_text(descriptor, 216, size) && size.width <= 216);
            found_detail = true;
        }
    }

    assert(found_timing && found_detail);

#if PORTAOS_XIP
    screen.timing(portaos::core_mhz * 1000 * 1035, portaos::core_mhz * 1000 * 5, sample);
#else
    screen.timing(portaos::core_mhz * 1000 * 35, portaos::core_mhz * 1000 * 5, sample);
#endif

    assert(display.refresh() && output.pixels == 0); // No diagnostic redraw loop.
    std::printf("render sequence digest: %08x\n", output.digest);
}
