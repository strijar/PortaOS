/* LPC4320 I2C0 transactions adapted from PortaOS audio.cpp, derived from
 * local Mayhem fd78b3b159f108d866931038dfdb2c6832ea447f.
 * Copyright (C) 2014, 2017 Jared Boone, ShareBrained Technology, Inc.
 * GPL-2.0-or-later; see licenses/GPL-2.0.txt.
 */

#include "clock_bus.hpp"
#include "platform/lpc4320/platform.hpp"
#include "platform/lpc4320/i2c_start.hpp"

namespace portaos::clock_bus {

namespace {

constexpr uintptr_t bus = 0x400a1000;

bool state(uint32_t expected) noexcept {
    const uint32_t begin = cycle_count();

    while (!(reg(bus) & 8))
        if (cycle_count() - begin > 200 * 10000)
            return false;

    return (reg(bus + 4) & 0xf8) == expected;
}

bool start(uint8_t address, bool repeated = false) noexcept {
    i2c_start_condition(reg(bus), reg(bus + 0x18), repeated);

    if (!state(repeated ? 0x10 : 8))
        return false;

    reg(bus + 0x18) = 32;
    reg(bus + 8) = address;
    reg(bus + 0x18) = 8;

    return state((address & 1) ? 0x40 : 0x18);
}

bool send(uint8_t value) noexcept {
    reg(bus + 8) = value;
    reg(bus + 0x18) = 8;

    return state(0x28);
}

bool finish(bool ok) noexcept {
    reg(bus) = 16;
    reg(bus + 0x18) = 8 | 32 | 4;

    const uint32_t begin = cycle_count();

    while (reg(bus) & 16)
        if (cycle_count() - begin > 200 * 10000) {
            reg(bus + 0x18) = 0x6c;
            reg(bus) = 64;
            return false;
        }

    return ok;
}

}

bool read(uint8_t address, uint8_t &value) noexcept {
    bool ok = start(0xc0) && send(address) && start(0xc1, true);

    if (ok) {
        reg(bus + 0x18) = 8 | 4;
        ok = state(0x58);
        value = reg(bus + 8);
    }

    return finish(ok);
}

bool write(uint8_t address, uint8_t value) noexcept {
    return finish(start(0xc0) && send(address) && send(value));
}

}
