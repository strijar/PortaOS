#include "boot_trace.hpp"
#include "platform.hpp"

// Fatal indication. Pre-r6 LED pinout/polarity: local Mayhem common/gpio.hpp
// map_led_usb/map_led_rx/map_led_tx, non-PRALINE GPIO defaults (active high).
// MMIO: local libopencm3 LPC43xx gpio.h and scu.h. No RF control is touched.

static void set_leds(uint32_t stage) noexcept {
    using portaos::reg;

    constexpr uint32_t mask = (1u << 1) | (1u << 2) | (1u << 8);
    const uint32_t     bits = ((stage & 3) << 1) | ((stage & 4) << 6);

    reg(0x40051400) |= 1;   // M4 BUS shared peripheral branch.
    reg(0x40051410) |= 1;   // GPIO.
    reg(0x40051530) |= 1;   // SCU.
    reg(0x40086204) = 0x10; // P4_1 GPIO2[1] USB.
    reg(0x40086208) = 0x10; // P4_2 GPIO2[2] RX.
    reg(0x40086330) = 0x10; // P6_12 GPIO2[8] TX LED only.
    reg(0x400f6288) = mask & ~bits;
    reg(0x400f6208) = bits;
    reg(0x400f6008) |= mask;
    asm volatile("dsb" ::: "memory");
}

// Visible failure code without relying on SysTick/DWT/TIMER0.
// A fixed instruction loop is intentional: timing need only be human-readable
// at either boot 96 MHz or final 200 MHz. USB stays on, RX pulses.
// Bit 8 selects TX on as the marker for detailed I2C errors.

extern "C" [[noreturn]] void portaos_boot_error(uint32_t pulses) noexcept {
    asm volatile("cpsid i" ::: "memory");

    const auto pause = [] {
        for (uint32_t count = 0; count < 12000000; ++count)
            asm volatile("nop");
    };

    const uint32_t base = (pulses & 0x100) ? 5 : 1;

    pulses &= 0xff;

    for (;;) {
        for (uint32_t count = 0; count < pulses; ++count) {
            set_leds(base | 2);
            pause();
            set_leds(base);
            pause();
        }

        for (unsigned count = 0; count < 5; ++count)
            pause();
    }
}

extern "C" void portaos_leds_off() noexcept {
    set_leds(0);
}
