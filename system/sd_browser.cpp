#include "sd_browser.hpp"

#include "sd_browser_view.hpp"
#include "theme.hpp"
#include "controls_keyboard.hpp"
#include "boards/h4m/sd.hpp"
#include "boards/h4m/lcd.hpp"
#include "platform/lpc4320/platform.hpp"
#include "platform/lpc4320/boot_trace.hpp"
#include "boards/h4m/audio.hpp"
#include "boards/h4m/rf_bus.hpp"
#include "storage/fat.hpp"
#include "storage/app_load.hpp"
#include "app_abi.hpp"
#include "platform/lpc4320/m4_payload.hpp"
#include "app_gui.hpp"
#include "fonts/fonts.hpp"
#include "display/display.hpp"
#include <memory>

extern "C" char          __app_code_start[];
extern "C" const uint8_t __kernel_build_id[];

namespace {

#if PORTAOS_MEMORY_DIAGNOSTICS

uint32_t app_stack_used = 0, app_stack_capacity = 0;
bool     memory_result = false;

#endif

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

using Browser = std::unique_ptr<portaos::SdBrowserView>;

Browser open_browser(lacon::Object &root, lacon::Group &group, bool rescan_focus = false) {
    Browser browser(new (std::nothrow) portaos::SdBrowserView);

    check(bool(browser));
    browser->init(root, group, rescan_focus);
    return browser;
}

#if PORTAOS_XIP_AHB_DATA

bool app_pump(void *cookie) {
    auto                    &gui = *static_cast<portaos::AppGui *>(cookie);
    portaos::controls::Event input;

    if (portaos::controls::overflow())
        return false;

    if (portaos::controls::poll(input)) {
        if (!gui.feed(input))
            return false;
    } else
        asm volatile("wfi");

    return gui.refresh();
}

#endif

const char *load_app(const portaos::Fat::Entry &file, char (&message)[32], lacon::Object &root, lacon::Display &display) {
#if PORTAOS_XIP_AHB_DATA
    portaos::Fat        volume(read_sector, nullptr, portaos::sd::status().sectors);
    portaos::app::Image image;

    if (!volume.mount())
        return volume.error_text();

    const auto map = [](void *, uint32_t address, uint32_t) -> uint8_t * {
        // Called only for segments validated against our live linker boundary.
        return reinterpret_cast<uint8_t *>(address);
    };

    if (!portaos::dsp_parked())
        portaos::stop(0xe032);

    const auto result = portaos::app::load(volume, file, reinterpret_cast<uintptr_t>(__app_code_start), map, nullptr, image, __kernel_build_id, PORTAOS_APP_VERIFY);

    // Temporary fast mode skips payload CRC/readback; metadata bounds still apply.

    switch (result) {
        case portaos::app::Error::None: {
            struct Launch {
                const portaos::app::Image &image;
                bool                       started = false;
            } launch { image };

            const auto start = [](void *cookie, uint32_t mode) -> bool {
                auto &state = *static_cast<Launch *>(cookie);

                if (mode > 1 || !portaos::dsp_parked() || !state.image.dsp_entry)
                    return false;

                if (mode == 1 && !portaos::rf_bus::enable_rx()) {
                    if (!portaos::rf_bus::stop())
                        portaos::stop(0xe034);

                    return false;
                }

                if (!mode && !portaos::rf_bus::stop())
                    portaos::stop(0xe034);

                state.started = portaos::dsp_start(state.image.dsp_entry, state.image.dsp_stack_begin, state.image.dsp_stack_end, mode);

                if (!state.started && !portaos::rf_bus::stop())
                    portaos::stop(0xe034);

                return state.started;
            };

            const auto stop = []() -> bool {
                if (!portaos::dsp_stop())
                    portaos::stop(0xe033);

                if (!portaos::rf_bus::stop())
                    portaos::stop(0xe034);

                return true;
            };

            const auto retune = [](uint32_t frequency, uint32_t lna, uint32_t vga) -> int32_t {
                const int32_t result = portaos::rf_bus::retune_rx(frequency, lna, vga);

                if (result)
                    return result;

                return portaos::dsp_rx_configure() ? 0 : -11;
            };

            portaos::AppGui             gui(root, display, app_pump);
            const portaos::app::Context context { portaos::app::Abi, sizeof(portaos::app::Context), image.stack_begin, image.stack_end, &gui.api(), portaos::m4_ping, portaos::dsp_status, start, &launch, portaos::audio::prepare, portaos::audio::volume, portaos::rf_bus::prepare_rx, stop, retune };
            uint32_t                    control, ipsr, psp, msp, mask;

            if (!gui.valid())
                return "APP GUI allocation";

            asm volatile("mrs %0, control\n mrs %1, ipsr\n mrs %2, psp\n mrs %3, msp\n mrs %4, primask"
                         : "=r"(control), "=r"(ipsr), "=r"(psp), "=r"(msp), "=r"(mask));

            if ((control & 3) || ipsr)
                return "APP invalid context";

#if PORTAOS_MEMORY_DIAGNOSTICS
            portaos::stack_paint(reinterpret_cast<uint32_t *>(image.stack_begin), reinterpret_cast<uint32_t *>(image.stack_end));
#endif

            portaos::controls::discard();

            asm volatile("dsb\n isb" ::: "memory");

            const int32_t code = portaos::app::portaos_app_call(image.entry, image.stack_end, &context);
            uint32_t      returned_control, returned_psp, returned_msp, returned_mask;

            asm volatile("mrs %0, control\n mrs %1, psp\n mrs %2, msp\n mrs %3, primask"
                         : "=r"(returned_control), "=r"(returned_psp), "=r"(returned_msp), "=r"(returned_mask));

            portaos::audio::volume(0);

            if (!portaos::dsp_stop())
                portaos::stop(0xe033); // Do not free GUI/reload app until M4 parks.

            portaos::audio::shutdown();

            if (!portaos::rf_bus::stop())
                portaos::stop(0xe034); // Cannot acknowledge stopped RF bus/power.

            portaos::DspStatus dsp {};

            if (launch.started && (!portaos::dsp_status(&dsp) || dsp.result != 0))
                return "APP DSP failed";

            if (returned_control != control || returned_psp != psp || returned_msp != msp || returned_mask != mask)
                return "APP context mismatch";

#if PORTAOS_MEMORY_DIAGNOSTICS
            app_stack_used = portaos::stack_used(reinterpret_cast<const uint32_t *>(image.stack_begin), reinterpret_cast<const uint32_t *>(image.stack_end));
            app_stack_capacity = image.stack_end - image.stack_begin;
            memory_result = true;
#endif

            std::snprintf(message, sizeof(message), "APP returned %ld", static_cast<long>(code));
            return message;
        }

        case portaos::app::Error::Io:
            return "APP read failed";

        case portaos::app::Error::Format:
            return "Invalid APP format";

        case portaos::app::Error::Layout:
            return "APP layout mismatch";

        case portaos::app::Error::Range:
            return "Invalid APP memory";

        case portaos::app::Error::Checksum:
            return "APP CRC mismatch";

        case portaos::app::Error::Changed:
            return "APP changed";

        case portaos::app::Error::Memory:
            return "APP RAM mismatch";
    }

    return "APP error";

#else
    (void) file;
    (void) message;
    (void) root;
    (void) display;
    return "APP needs AHB data";

#endif
}

void service(Browser &browser, lacon::Object &root, lacon::Group &group, portaos::ControlsKeyboard &keyboard, lacon::Display &display) {
    portaos::Fat::Entry file;

#if PORTAOS_MEMORY_DIAGNOSTICS
    if (browser->requested())
        memory_result = false;
#endif

    if (browser->take_app(file)) {
        if (portaos::controls::overflow())
            portaos::stop(0xe006);

#if PORTAOS_MEMORY_DIAGNOSTICS
        memory_result = false;
#endif

        browser.reset();

        char        message[32];
        const char *result = load_app(file, message, root, display);

        keyboard.reset();
        portaos::controls::discard();
        browser = open_browser(root, group, true);
        browser->error(result);
        return;
    }

    if (!browser->requested())
        return;

    if (browser->rescan()) {
        // Release all old state before allocating its replacement.
        browser.reset();
        browser = open_browser(root, group, true);
    }

    scan(*browser);
}

}

[[noreturn]] void sd_browser(lacon::Object &root, lacon::Font &font, lacon::Display &display) {
    lacon::Font               small(portaos::jetbrains_12);
    lacon::Group              group;
    portaos::ControlsKeyboard keyboard(group);

    check(small.valid() && keyboard.valid() && portaos::theme::init(font, small) && root.add_style(portaos::theme::screen));

    if (!portaos::cycle_counter_start())
        portaos::stop(0xe008);

    Browser browser = open_browser(root, group);

    check(display.refresh());
    portaos::lcd::backlight(true);
    portaos_leds_off();
    scan(*browser);
    check(display.refresh());
    portaos::controls::start();

    for (;;) {
        portaos::controls::Event event;

        while (portaos::controls::poll(event)) {
            check(keyboard.feed(event));
            service(browser, root, group, keyboard, display);
        }

        if (portaos::controls::overflow())
            portaos::stop(0xe006);

        service(browser, root, group, keyboard, display);

#if PORTAOS_MEMORY_DIAGNOSTICS
        if (memory_result)
            browser->memory(portaos::heap_peak_bytes(), portaos::stack_used_bytes(), app_stack_used, app_stack_capacity);
#endif

        check(display.refresh());
        asm volatile("wfi");
    }
}

uint32_t lcd_flush_cycles = 0;
