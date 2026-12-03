/* PLL1/IDIVC boot clock configuration adapted from Mayhem portapack.cpp,
 * commit fd78b3b159f108d866931038dfdb2c6832ea447f.
 * Copyright (C) 2014 Jared Boone, ShareBrained Technology, Inc.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2, or (at your option)
 * any later version. This program is distributed WITHOUT ANY WARRANTY;
 * without even the implied warranty of MERCHANTABILITY or FITNESS FOR
 * A PARTICULAR PURPOSE. See licenses/GPL-2.0.txt for the license text.
 */

#include "platform.hpp"

extern "C" {

volatile uint32_t portaos_status;

#if PORTAOS_XIP && PORTAOS_XIP_FAST_SPIFI
bool portaos_spifi_fast() noexcept;
#endif
}

namespace portaos {

namespace {

uint32_t running_mhz = 12;

}

volatile uint32_t &reg(uintptr_t address) noexcept {
    return *reinterpret_cast<volatile uint32_t *>(address);
}

bool platform_init() noexcept {
#if PORTAOS_XIP
    // Validate the ROM clock tree first: changing PLL1 would stall XIP fetches.
    // Mayhem board.cpp __early_init: PLL1 IRC*24, IDIVC /3, IDIVB /9.

    static_assert(core_mhz == 96, "First XIP test preserves the ROM 96 MHz clock");

    constexpr uint32_t pll_mask = (31u << 24) | (255u << 16) | (3u << 12) | 0x83u;
    constexpr uint32_t pll_value = (1u << 24) | (23u << 16) | (1u << 7);
    constexpr uint32_t divider_mask = (31u << 24) | (15u << 2) | 1u;
    constexpr uint32_t base_mask = (31u << 24) | 1u;

    if ((reg(0x40050044) & pll_mask) != pll_value || !(reg(0x40050040) & 1u) ||
        (reg(0x40050050) & divider_mask) != ((9u << 24) | (2u << 2)) ||
        (reg(0x4005004c) & divider_mask) != ((9u << 24) | (8u << 2)) ||
        (reg(0x4005006c) & base_mask) != (14u << 24) ||
        (reg(0x40050070) & base_mask) != (13u << 24) ||
        !(reg(0x4000301c) & 1u))
        stop(0xe009); // Unexpected boot clocks or inactive SPIFI memory mode.

    running_mhz = 96;
#else
    // UM10503 CGU BASE_M4_CLK: IRC=1, AUTOBLOCK=1, PD=0.
    reg(0x4005006c) = (1u << 24) | (1u << 11);
    asm volatile("dsb\n isb" ::: "memory");
#endif

    // CCU1 M4 BUS, GPIO and SCU branch clocks: RUN=1.
    reg(0x40051400) |= 1;
    reg(0x40051410) |= 1;
    reg(0x40051530) |= 1;

#if PORTAOS_XIP && PORTAOS_XIP_FAST_SPIFI
    if (!portaos_spifi_fast())
        stop(0xe00a);
#endif

    // Polling SysTick on the checked core clock. No IRQs.

    reg(0xe000e010) = 0;
    reg(0xe000e014) = 0xffffff;
    reg(0xe000e018) = 0;
    reg(0xe000e010) = 5;
    delay_us(10);

#if !PORTAOS_XIP
    if (core_mhz == 96) {
        // Mayhem boot scheme: IRC 12 MHz * 24 = 288 MHz PLL1, IDIVC /3 = 96 MHz.
        // M4 remains on IRC until PLL is locked and divider configured.

        constexpr uint32_t pll = (1u << 24) | (23u << 16) | (1u << 11) | (1u << 7);

        reg(0x40050044) = pll | 1u; // PD=1, DIRECT=1, FBSEL=0, NSEL=0.
        delay_us(10);
        reg(0x40050044) = pll;

        unsigned timeout = 2000;

        while (!(reg(0x40050040) & 1u) && timeout) {
            delay_us(10);
            --timeout;
        }

        if (!(reg(0x40050040) & 1u))
            stop(0xe003); // Remain on IRC; never report a fictitious fast clock.

        reg(0x40050050) = (9u << 24) | (1u << 11) | (2u << 2); // IDIVC: PLL1 /3.
        reg(0x4005006c) = (14u << 24) | (1u << 11);            // BASE_M4: IDIVC, AUTOBLOCK.
        asm volatile("dsb\n isb" ::: "memory");
        running_mhz = 96;
    }
#endif

    // RESET_ACTIVE_STATUS1: 0 means reset asserted for M0APP.

    return (reg(0x40053154) & (1u << 24)) == 0;
}

void delay_us(uint32_t us) noexcept {
    const uint32_t period = reg(0xe000e014) + 1;

    while (us--) {
        const uint32_t start = reg(0xe000e018);

        for (;;) {
            const uint32_t now = reg(0xe000e018);
            const uint32_t elapsed = start >= now ? start - now : start + period - now;

            if (elapsed >= running_mhz)
                break;
        }
    }
}

bool cycle_counter_start() noexcept {
    // libopencm3 cm3/scs.h: DEMCR.TRCENA, DWT_CTRL.CYCCNTENA, DWT_CYCCNT.

    reg(0xe000edfc) |= 1u << 24;
    reg(0xe0001004) = 0;
    reg(0xe0001000) |= 1u;

    const uint32_t before = cycle_count();

    delay_us(10);
    return cycle_count() != before;
}

void delay_ms(uint32_t ms) noexcept {
    while (ms--)
        delay_us(1000);
}

[[noreturn]] void stop(uint32_t status) noexcept {
    asm volatile("cpsid i" ::: "memory");
    portaos_status = status;

    for (;;)
        asm volatile("wfi");
}

}
