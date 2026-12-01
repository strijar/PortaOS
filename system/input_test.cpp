#include "input_test.hpp"
#include "input_screen.hpp"
#include "fonts/fonts.hpp"
#include "controls_keyboard.hpp"
#include "boards/h4m/lcd.hpp"
#include "platform/lpc4320/platform.hpp"
#include "display/display.hpp"

uint32_t lcd_flush_cycles = 0;

[[noreturn]] void input_test(lacon::Object &root, lacon::Font &font, lacon::Display &display) {
    lacon::Font               small(portaos::jetbrains_12);
    portaos::InputScreen      screen;
    lacon::Group              group;
    portaos::ControlsKeyboard keyboard(group);

    if (!small.valid() || !keyboard.valid() || !screen.init(root, font, small, group))
        portaos::stop(0xe004);

    if (!portaos::cycle_counter_start())
        portaos::stop(0xe008);

    if (!display.valid() || !display.refresh())
        portaos::stop(0xe005);

#if PORTAOS_MEMORY_DIAGNOSTICS
    screen.memory(portaos::heap_peak_bytes(), portaos::stack_used_bytes());

    if (!display.refresh())
        portaos::stop(0xe005);
#endif

    portaos::lcd::backlight(true);
    portaos_status = 0x102;
    portaos::controls::start();

    for (;;) {
        portaos::controls::Event event;

        while (portaos::controls::poll(event)) {
            if (portaos::controls::overflow())
                portaos::stop(0xe006); // Never silently lose a release and leave Select pressed.

            if (event.button == 5)
                screen.turn(event.value);

            if (!keyboard.feed(event))
                portaos::stop(0xe007);
        }

        if (portaos::controls::overflow())
            portaos::stop(0xe006);

        if (display.pending()) {
            const uint32_t start = portaos::cycle_count();

            lcd_flush_cycles = 0;
            render_profile = {};

            if (!display.refresh())
                portaos::stop(0xe005);

            const uint32_t elapsed = portaos::cycle_count() - start;

#if PORTAOS_MEMORY_DIAGNOSTICS
            (void) elapsed;
            screen.memory(portaos::heap_peak_bytes(), portaos::stack_used_bytes());
#else
            screen.timing(elapsed, lcd_flush_cycles, render_profile);
#endif

            // Diagnostic header is rendered separately and excluded from its own measurement.
            if (!display.refresh())
                portaos::stop(0xe005);
        }

        // A tick arriving just before WFI costs at most one extra millisecond.
        asm volatile("wfi");
    }
}
