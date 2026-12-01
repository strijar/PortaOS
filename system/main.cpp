#include "boards/h4m/lcd.hpp"
#include "platform/lpc4320/platform.hpp"
#include "platform/lpc4320/boot_trace.hpp"

#if PORTAOS_INPUT
#include "input_test.hpp"
#if PORTAOS_SD_BROWSER
#include "sd_browser.hpp"
#endif
#endif

#if PORTAOS_GUI
#include "display/display.hpp"
#include "widgets/label.hpp"
#include "fonts/fonts.hpp"
#include <new>

namespace {

alignas(4) uint8_t pixels[240 * 8 * 2];

class LcdOutput : public lacon::DisplayOutput {
  public:
    bool flush(const lacon::Area &area, const lacon::DrawBuffer &buffer, lacon::Point origin) noexcept override {
        if (buffer.format() != lacon::ColorFormat::RGB565 || area.empty() ||
            area.x1 < 0 || area.y1 < 0 || area.x2 >= 240 || area.y2 >= 320 ||
            area.x1 < origin.x || area.y1 < origin.y ||
            uint32_t(area.x2 - origin.x) >= buffer.width() || uint32_t(area.y2 - origin.y) >= buffer.height())
            return false;

#if PORTAOS_INPUT && !PORTAOS_M0
        const uint32_t start = portaos::cycle_count();
#endif

        portaos::lcd::window(area.x1, area.y1, area.x2, area.y2);

        for (int y = area.y1; y <= area.y2; ++y) {
            const uint8_t *source = buffer.pixel(area.x1 - origin.x, y - origin.y);

            portaos::lcd::pixels(source, size_t(area.width()));
        }

#if PORTAOS_INPUT && !PORTAOS_M0
        lcd_flush_cycles += portaos::cycle_count() - start;
#endif

        return true; // Bus transfer complete, not a claim of visual verification.
    }
};

#if !PORTAOS_INPUT
bool label(lacon::Object &parent, lacon::Font &font, const char *text, int y) noexcept {
    auto *item = new (std::nothrow) lacon::Label(&parent);

    return item && item->set_font(font) && item->set_text(text) &&
           item->set_position(8, y) && item->set_size(224, 45) &&
           item->set_local_style(lacon::StyleProperty::TextColor, lacon::Color::hex(0xffffff));
}
#endif

[[noreturn]] void gui() {
    lacon::Font       font(portaos::jetbrains_16);
    lacon::Object     root;
    lacon::DrawBuffer buffer;
    LcdOutput         output;

    if (!font.valid() || !root.set_size(240, 320) ||
#if !PORTAOS_SD_BROWSER
        !root.set_local_style(lacon::StyleProperty::BgColor, lacon::Color::hex(0x102030)) ||
        !root.set_local_style(lacon::StyleProperty::BgOpacity, 255) ||
#endif
        !buffer.attach(pixels, sizeof(pixels), 240, 8, lacon::ColorFormat::RGB565))
        portaos::stop(0xe004);

#if !PORTAOS_INPUT
    if (!label(root, font, "PortaOS", 95) || !label(root, font, "System started", 145))
        portaos::stop(0xe004);
#endif

    lacon::Display display(root, buffer, output, lacon::Size { 240, 320 });

#if PORTAOS_SD_BROWSER
    sd_browser(root, font, display);
#elif PORTAOS_INPUT
    input_test(root, font, display);
#endif

    if (!display.valid() || !display.refresh())
        portaos::stop(0xe005);

    portaos::lcd::backlight(true);
    portaos::stop(0x100); // All GUI flushes completed; owner verifies the LCD.
}

}
#endif

extern "C" int app_main() {
    portaos_status = 1;

    if (!portaos::platform_init())
        portaos::stop(0xe001);

    portaos_boot_trace(7);
    portaos_status = 2;

    if (!portaos::lcd::init())
        portaos::stop(0xe002);

    portaos_status = 3;

#if PORTAOS_GUI
    gui();
#else
    portaos::lcd::color_bars();
    portaos::lcd::backlight(true);
    portaos::stop(0x101);
#endif
}
