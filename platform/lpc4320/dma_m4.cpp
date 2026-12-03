/* LPC4320 GPDMA clock/reset setup derived from local Mayhem
 * fd78b3b159f108d866931038dfdb2c6832ea447f, firmware/common/gpdma.hpp.
 * Copyright (C) 2014 Jared Boone, ShareBrained Technology, Inc.
 * GPL-2.0-or-later; see licenses/GPL-2.0.txt.
 */

#include "dma_m4.hpp"
#include "platform.hpp"

namespace portaos::dma {

namespace {

constexpr uintptr_t controller = 0x40002000, branch = 0x40051440;
bool                initialized;

bool channels_idle() noexcept {
    if (reg(controller + 0x1c))
        return false;

    for (unsigned index = 0; index < 8; ++index)
        if (reg(controller + 0x110 + index * 0x20) & ((1u << 17) | 1u))
            return false;

    return true;
}

}

bool ready() noexcept {
    // Do not access controller registers if its branch clock was removed.

    return initialized && (reg(branch) & 1) && (reg(controller + 0x30) & 7) == 1;
}

bool idle() noexcept {
    return ready() && channels_idle();
}

bool initialize() noexcept {
    if (initialized)
        return ready();

    reg(branch) = 1;

    // Refuse to reset an inherited live transfer, including a halted channel
    // whose ENABLE bit has cleared but ACTIVE has not drained yet.

    if (!channels_idle())
        return false;

    reg(0x40053100) = (1u << 19) | ~reg(0x40053150);

    const uint32_t begin = reg(0x40084008);

    while (!(reg(0x40053150) & (1u << 19)))
        if (reg(0x40084008) - begin > 200 * 10000)
            return false;

    reg(controller + 0x30) = 1; // Enable both AHB masters in little-endian mode.
    asm volatile("dsb" ::: "memory");
    initialized = true;
    return idle();
}

}
