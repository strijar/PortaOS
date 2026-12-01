#include "input_test.hpp"
#include "platform/lpc4320/platform.hpp"
#include "platform/lpc4320/spifi_probe.hpp"
#include "boards/h4m/lcd.hpp"
#include "display/display.hpp"
#include "widgets/label.hpp"
#include <cstdio>
#include <new>

namespace {

bool line(lacon::Object &root, lacon::Font &font, int y, const char *text) noexcept {
    auto *label = new (std::nothrow) lacon::Label(&root);

    return label && label->set_font(font) && label->set_text(text) &&
           label->set_position(8, y) && label->set_size(224, 36) &&
           label->set_local_style(lacon::StyleProperty::TextColor, lacon::Color::hex(0xffffff));
}

bool value(lacon::Object &root, lacon::Font &font, int y, const char *format, uint32_t number) noexcept {
    char text[32];

    std::snprintf(text, sizeof(text), format, static_cast<unsigned long>(number));
    return line(root, font, y, text);
}

}

[[noreturn]] void input_test(lacon::Object &root, lacon::Font &font, lacon::Display &display) {
    portaos::SpifiProbe result {};

    if (!portaos::cycle_counter_start())
        portaos::stop(0xe008);

    portaos::spifi_probe(result);

    if (!line(root, font, 0, "SPIFI cache") ||
        !value(root, font, 40, "L %08lX", result.limit) ||
        !value(root, font, 80, "T %08lX", result.control) ||
        !value(root, font, 120, "M %08lX", result.command) ||
        !value(root, font, 160, "C %lu us", result.cached_cycles / portaos::core_mhz) ||
        !value(root, font, 200, "U %lu us", result.uncached_cycles / portaos::core_mhz) ||
        !line(root, font, 240, result.cached_hash == result.uncached_hash ? "Data: same" : "Data: DIFFER") ||
        !line(root, font, 280, "4096 x 32 bit"))
        portaos::stop(0xe004);

    if (!display.valid() || !display.refresh())
        portaos::stop(0xe005);

    portaos::lcd::backlight(true);
    portaos::stop(result.cached_hash == result.uncached_hash ? 0x103 : 0xe00b);
}

uint32_t lcd_flush_cycles = 0;
