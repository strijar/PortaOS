#include "platform.hpp"
#include "core_link.hpp"
#include "boot_trace.hpp"

extern "C" {
volatile uint32_t portaos_status;
}

namespace portaos {

volatile uint32_t &reg(uintptr_t address) noexcept {
    return *reinterpret_cast<volatile uint32_t *>(address);
}

bool m4_ping(uint32_t token) noexcept {
    auto          &link = core_link();
    const uint32_t sequence = link.request + 1;
    const uint32_t start = cycle_count();

    link.token = token;
    asm volatile("dmb" ::: "memory");
    link.request = sequence;
    asm volatile("dsb\n sev" ::: "memory");

    while (link.response != sequence)
        if (cycle_count() - start > core_mhz * 10000)
            return false;

    asm volatile("dmb" ::: "memory");
    return link.result == (token ^ PingMask);
}

bool platform_init() noexcept {
    const auto &link = core_link();

    // M4 completed the RAM probe, core/SPIFI clock transition and TIMER0 setup.
    if (((reg(0xe000ed00) >> 4) & 0xfff) != 0xc20 || link.magic != CoreReady ||
        ((link.m4_cpu >> 4) & 0xfff) != 0xc24 || link.mhz != core_mhz ||
        reg(0x40050044) != 0x04091880 ||
        !(reg(0x40050040) & 1))
        return false;

    return cycle_counter_start() && m4_ping(0x424f4f54);
}

void delay_us(uint32_t us) noexcept {
    while (us--) {
        const uint32_t start = cycle_count();

        while (cycle_count() - start < core_mhz)
            asm volatile("nop");
    }
}

bool cycle_counter_start() noexcept {
    const uint32_t before = cycle_count();

    // Do not wait on a possibly stopped timer to validate the timer itself.
    for (unsigned i = 0; i < 100; ++i)
        asm volatile("nop");

    return cycle_count() != before;
}

void delay_ms(uint32_t ms) noexcept {
    while (ms--)
        delay_us(1000);
}

[[noreturn]] void stop(uint32_t status) noexcept {
    asm volatile("cpsid i" ::: "memory");
    portaos_status = status;

    portaos_boot_error(status == 0xe001 ? 6 : 7);
}
}
