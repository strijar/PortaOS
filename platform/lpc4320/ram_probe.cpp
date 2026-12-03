#include "ram_probe.hpp"
#include "platform.hpp"
#include <initializer_list>

namespace portaos {

RamProbe ram_probe;

}

extern "C" bool portaos_ram_probe(portaos::RamProbe *result) noexcept {
    using namespace portaos;

    *result = {};

    // Local reference: libopencm3 lpc43xx/ccu.h and creg.h; UM10503
    // memory map and ETBCFG. Entire AHB range is unused at this startup point.

    reg(0x40051400) |= 1; // CLK_M4_BUS.RUN
    reg(0x40051538) |= 1; // CLK_M4_CREG.RUN
    asm volatile("dsb\n isb" ::: "memory");
    reg(0x40043128) |= 1; // ETBCFG: AHB SRAM, not Embedded Trace Buffer.
    asm volatile("dsb\n isb" ::: "memory");

    if (!(reg(0x40043128) & 1)) {
        result->failed_address = 0x40043128;
        result->expected = 1;
        result->actual = reg(0x40043128);
        return false;
    }

    if (reg(0x40053154) & (1u << 24)) {
        result->failed_address = 0x40053154;
        result->expected = 0;
        result->actual = reg(0x40053154);
        return false;
    }

    constexpr uintptr_t begin = 0x20000000, end = 0x20010000;

    // Fill the whole range before verifying, detecting aliasing across banks
    // as well as read/write mismatches. Two complementary address patterns.

    for (uint32_t pattern : { 0x55aa55aau, 0xaa55aa55u }) {
        for (uintptr_t address = begin; address < end; address += 4)
            reg(address) = uint32_t(address) ^ pattern;

        asm volatile("dsb" ::: "memory");

        for (uintptr_t address = begin; address < end; address += 4) {
            const uint32_t expected = uint32_t(address) ^ pattern;
            const uint32_t actual = reg(address);

            if (actual != expected) {
                result->failed_address = address;
                result->expected = expected;
                result->actual = actual;
                return false;
            }
        }
    }

    for (uintptr_t address = begin; address < end; address += 4)
        reg(address) = 0;

    asm volatile("dsb" ::: "memory");
    result->passed = 7;
    return true;
}
