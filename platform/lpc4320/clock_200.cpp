/* Clock sequence adapted from Mayhem application/portapack.cpp and
 * clock_manager.cpp, commit fd78b3b159f108d866931038dfdb2c6832ea447f.
 * Copyright (C) 2014 Jared Boone, ShareBrained Technology, Inc.
 * GPL version 2 or (at your option) any later version, WITHOUT ANY WARRANTY.
 * See licenses/GPL-2.0.txt.
 * SPIFI setup from Mayhem board.cpp, Apache-2.0:
 * Copyright (C) 2006-2013 Giovanni Di Sirio;
 * Copyright (C) 2014 Jared Boone, ShareBrained Technology.
 * See licenses/Apache-2.0.txt.
 */

#include <cstdint>

// Entire transition executes from SRAM0 with M0 held reset and IRQs disabled.
// No calls or Flash data references are allowed here (including literal pools).

extern "C" __attribute__((section(".ramfunc"), noinline)) bool portaos_clock_200() noexcept {
    auto *const        cgu = reinterpret_cast<volatile uint32_t *>(0x40050000);
    auto *const        scu = reinterpret_cast<volatile uint32_t *>(0x40086180);
    auto              &spifi = *reinterpret_cast<volatile uint32_t *>(0x40003000);
    constexpr uint32_t autoblock = 1u << 11;
    constexpr uint32_t pll = (4u << 24) | (9u << 16) | (1u << 12) | autoblock;

    for (unsigned pin = 3; pin <= 8; ++pin)
        scu[pin] = 0xf3;

    spifi = 0x6001ffff;
    cgu[0x70 / 4] = (1u << 24) | autoblock; // SPIFI on IRC before PLL changes.
    cgu[0x6c / 4] = (1u << 24) | autoblock;
    asm volatile("dsb\n isb" ::: "memory");
    cgu[0x44 / 4] = pll | 1;
    cgu[0x44 / 4] = pll;

    unsigned timeout = 100000;

    while (!(cgu[0x40 / 4] & 1) && --timeout)
        asm volatile("nop");

    if (!timeout)
        return false; // IRC still supports XIP and a diagnostic halt.

    cgu[0x50 / 4] = (9u << 24) | autoblock;             // PLL1 /1.
    cgu[0x4c / 4] = (9u << 24) | autoblock | (1u << 2); // PLL1 /2.
    cgu[0x6c / 4] = (14u << 24) | autoblock;            // 100 MHz intermediate step.
    asm volatile("dsb\n isb" ::: "memory");

    // At least 100 us at 100 MHz, exceeding UM10503's 50 us requirement.

    for (unsigned i = 0; i < 10000; ++i)
        asm volatile("nop");

    cgu[0x44 / 4] = pll | (1u << 7);         // DIRECT: core 200 MHz.
    cgu[0x70 / 4] = (13u << 24) | autoblock; // SPIFI 100 MHz.
    asm volatile("dsb\n isb" ::: "memory");

    return cgu[0x44 / 4] == (pll | (1u << 7)) && (cgu[0x40 / 4] & 1) &&
           cgu[0x50 / 4] == ((9u << 24) | autoblock) &&
           cgu[0x4c / 4] == ((9u << 24) | autoblock | 4) && spifi == 0x6001ffff;
}
