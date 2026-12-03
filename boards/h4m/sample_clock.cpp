/* Si5351C pre-r6 clock routing derived from local Mayhem
 * fd78b3b159f108d866931038dfdb2c6832ea447f, application/clock_manager.cpp,
 * hw/si5351.hpp and common/hackrf_hal.hpp.
 * Copyright (C) 2014 Jared Boone, ShareBrained Technology, Inc.
 * GPL-2.0-or-later; see licenses/GPL-2.0.txt.
 */

#include "sample_clock.hpp"
#include "clock_bus.hpp"

namespace portaos::sample_clock {

namespace {

bool owned;

bool checked(uint8_t address, uint8_t value) noexcept {
    uint8_t actual;

    return clock_bus::write(address, value) && clock_bus::read(address, actual) && actual == value;
}

bool mask(bool disable) noexcept {
    uint8_t value;

    return clock_bus::read(3, value) && checked(3, disable ? value | 0x37 : value & ~0x37u);
}

bool boot_reference() noexcept {
    // PLLA is shared with CLK7: validate the fixed boot contract, never reset
    // or retune either PLL here. CLK4/5 use independent integer MS4/MS5.

    constexpr uint8_t pll[] = { 0, 1, 0, 14, 0, 0, 0, 0 };
    uint8_t           value;

    if (!clock_bus::read(0, value) || (value & 0xa0) ||
        !clock_bus::read(15, value) || value != 0 ||
        !clock_bus::read(23, value) || value != 0x4c ||
        !clock_bus::read(91, value) || value != 20 ||
        !clock_bus::read(92, value) || value != 0 ||
        !clock_bus::read(3, value) || (value & 0xb7) != 0x37)
        return false;

    for (unsigned i = 0; i < sizeof(pll); ++i)
        if (!clock_bus::read(26 + i, value) || value != pll[i])
            return false;

    return true;
}

}

bool stop() noexcept {
    if (!owned)
        return true;

    if (!mask(true))
        return false; // Retain ownership; caller must not claim clocks are off.

    bool ok = checked(16, 0x8f);

    ok = checked(17, 0xd8) && ok;
    ok = checked(18, 0xc8) && ok;
    ok = checked(20, 0xde) && ok;
    ok = checked(21, 0xcd) && ok;

    if (ok)
        owned = false;

    return ok;
}

int32_t prepare() noexcept {
    if (owned)
        return -1;

    if (!boot_reference())
        return -2;

    owned = true;

    // MS0 = 800 MHz / (162 + 73/96) = 4.9152 MHz.
    // CLK0 uses R_DIV=2, CLK1/2 select group MS0 with R_DIV=1.
    // CLK1 is inverted, CLK2 normal, matching pre-r6 CPLD/SGPIO phase.

    constexpr uint8_t registers[] = {
        0,
        96,
        0x10,
        0x4f,
        0x61,
        0,
        0,
        32,
        0,
        1,
        0,
        0x26,
        0,
        0,
        0,
        0,
        0,
        1,
        0,
        0x26,
        0,
        0,
        0,
        0
    };

    uint8_t fanout;
    bool    ok = mask(true) && checked(16, 0x8f) && checked(17, 0xd8) && checked(18, 0xc8) && checked(20, 0xde) && checked(21, 0xcd);

    // Bootstrap clears register 187. CLK1/2 use MS0 via the shared fanout,
    // which must be enabled separately from output power and register 3.
    // HackRF si5351c_regs.def: MS_FANOUT_EN is bit 4 of register 187.
    // Preserve XO/CLKIN fanout; CLK7 uses its own MS7 and is unaffected.
    // Retain this routing bit on Stop; the RF outputs are masked/powered down.

    ok = ok && clock_bus::read(187, fanout) && checked(187, fanout | 0x10);

    for (unsigned i = 0; ok && i < sizeof(registers); ++i)
        ok = checked(42 + i, registers[i]);

    // Independent MS4/MS5: 800 MHz / 20 = 40 MHz for RFFC5072/MAX2837.

    constexpr uint8_t if_divider[] = { 0, 1, 0, 8, 0, 0, 0, 0 };

    for (unsigned i = 0; ok && i < 16; ++i)
        ok = checked(74 + i, if_divider[i & 7]);

    ok = ok && checked(20, 0x5e) && checked(21, 0x4d);
    ok = ok && checked(16, 0x0f) && checked(17, 0x58) && checked(18, 0x48) && mask(false);

    if (!ok)
        return stop() ? -3 : -4;

    return 0;
}

}
