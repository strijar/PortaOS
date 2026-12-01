#include "sd_browser.hpp"
#include "sd_browser_view.hpp"
#include "theme.hpp"
#include "controls_keyboard.hpp"
#include "boards/h4m/sd.hpp"
#include "boards/h4m/lcd.hpp"
#include "platform/lpc4320/platform.hpp"
#include "storage/fat.hpp"
#include "fonts/fonts.hpp"
#include "display/display.hpp"

namespace {

void check(bool value) {
    if (!value)
        portaos::stop(0xe004);
}

bool read_sector(void *, uint32_t sector, uint8_t *buffer) {
    return portaos::sd::read(sector, buffer);
}

void scan(portaos::SdBrowserView &browser) {
    if (browser.rescan() && !portaos::sd::init()) {
        browser.error(portaos::sd::error_text());
        return;
    }

    portaos::Fat volume(read_sector, nullptr, portaos::sd::status().sectors);

    if (!volume.mount())
        browser.error(volume.error_text());
    else
        browser.load(volume);
}

}

[[noreturn]] void sd_browser(lacon::Object &root, lacon::Font &font, lacon::Display &display) {
    lacon::Font               small(portaos::jetbrains_12);
    lacon::Group              group;
    portaos::ControlsKeyboard keyboard(group);

    // Keep bounded name/path storage out of the 8 KiB call stack.

    static portaos::SdBrowserView browser;

    check(small.valid() && keyboard.valid() && portaos::theme::init(font, small) && root.add_style(portaos::theme::screen));

    if (!portaos::cycle_counter_start())
        portaos::stop(0xe008);

    browser.init(root, group);
    check(display.refresh());
    portaos::lcd::backlight(true);
    scan(browser);
    check(display.refresh());
    portaos::controls::start();

    for (;;) {
        portaos::controls::Event event;

        while (portaos::controls::poll(event)) {
            check(keyboard.feed(event));
            if (browser.requested())
                scan(browser);
        }

        if (portaos::controls::overflow())
            portaos::stop(0xe006);

        if (browser.requested())
            scan(browser);

        check(display.refresh());
        asm volatile("wfi");
    }
}

uint32_t lcd_flush_cycles = 0;
