/* SD pin/clock/command setup adapted from Mayhem board.cpp, sdc_lld.c and lpc43xx.c,
 * commit fd78b3b159f108d866931038dfdb2c6832ea447f.
 * ChibiOS/RT - Copyright (C) 2006-2013 Giovanni Di Sirio
 *              Copyright (C) 2014, 2018 Jared Boone, ShareBrained Technology
 * Licensed under the Apache License, Version 2.0; see licenses/Apache-2.0.txt.
 * You may obtain a copy at http://www.apache.org/licenses/LICENSE-2.0
 * Distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY
 * KIND, either express or implied. See the License for permissions/limitations.
 * PortaOS: bounded polling, IRC clock, single-sector PIO read, no RTOS/DMA.
 * Register offsets/PIO: NXP UM10503 chapter 21, tables 354, 373.
 */

#include "sd.hpp"
#include "platform/lpc4320/platform.hpp"

namespace portaos::sd {

namespace {

Status             state;
uint32_t           rca = 0;
constexpr uint32_t response = 1u << 6;
constexpr uint32_t crc = 1u << 8;
constexpr uint32_t command_errors = (1u << 1) | (1u << 6) | (1u << 8) | (1u << 12);
constexpr uint32_t data_errors = (1u << 7) | (1u << 9) | (1u << 10) | (1u << 11) | (1u << 13) | (1u << 15);

volatile uint32_t &io(uint32_t offset) noexcept {
    return reg(0x40004000 + offset);
}

bool fail(Error error, uint32_t detail) noexcept {
    state.error = error;
    state.detail = detail;

    return false;
}

bool expired(uint32_t start, uint32_t ms) noexcept {
    return uint32_t(cycle_count() - start) >= core_mhz * 1000u * ms;
}

bool clear(uint32_t offset, uint32_t mask) noexcept {
    const uint32_t start = cycle_count();

    while (io(offset) & mask) {
        if (expired(start, 100))
            return fail(Error::Timeout, io(offset));
    }

    return true;
}

bool command(uint32_t cmd, uint32_t argument, uint32_t flags) noexcept {
    state.command = cmd;
    io(0x44) = 0xffffffffu;
    io(0x28) = argument;
    io(0x2c) = cmd | flags | (1u << 13) | (1u << 31);

    if (!clear(0x2c, 1u << 31))
        return false;

    const uint32_t start = cycle_count();

    for (;;) {
        const uint32_t bits = io(0x44);

        if (bits & command_errors)
            return fail(Error::Controller, bits);

        if (bits & (1u << 2))
            return true;

        if (expired(start, 100))
            return fail(Error::Timeout, bits);
    }
}

bool r1(uint32_t cmd, uint32_t argument, uint32_t flags = 0) noexcept {
    if (!command(cmd, argument, response | crc | flags))
        return false;

    if (io(0x30) & 0xfdffe008u)
        return fail(Error::Response, io(0x30));

    return true;
}

bool update_clock() noexcept {
    io(0x28) = 0;
    io(0x44) = 0xffffffffu;
    io(0x2c) = (1u << 13) | (1u << 21) | (1u << 31);

    if (!clear(0x2c, 1u << 31))
        return false;
    return !(io(0x44) & (1u << 12)) || fail(Error::Controller, io(0x44));
}

}

bool init() noexcept {
    state = {};
    rca = 0;

    // SD_CLK pin CLK0; P1_6 CMD, P1_9..12 DAT0..3, P1_13 detect.

    reg(0x40086c00) = 0xdc;
    reg(0x40086098) = 0xc7;

    for (unsigned pin = 9; pin <= 12; ++pin)
        reg(0x40086080 + pin * 4) = 0xc7;

    reg(0x400860b4) = 0x47;
    reg(0x40086d80) = 0xa00;

    // Independent IRC 12 MHz base: no changes to PLL1/M4/SPIFI clocks.

    reg(0x40050090) = (1u << 24) | (1u << 11);
    reg(0x40051438) |= 1;
    reg(0x40052800) |= 1;
    reg(0x40053100) = (1u << 20) | ~reg(0x40053150); // Preserve other asserted resets.

    const uint32_t start = cycle_count();

    while (!(reg(0x40053150) & (1u << 20))) {
        if (expired(start, 100))
            return fail(Error::Timeout, reg(0x40053150));
    }

    io(0x80) = 1;
    io(0) = 7;

    if (!clear(0, 7) || !clear(0x80, 1))
        return false;

    io(0) = 0; // PIO, interrupt and DMA enable bits clear.
    io(0x24) = 0;
    io(0x04) = 1;
    io(0x18) = 0; // Native 1-bit bus.
    io(0x14) = 0xffffffffu;
    io(0x4c) = 16u | (15u << 16);
    io(0x10) = 0;
    io(0x0c) = 0;

    if (!update_clock())
        return false;

    io(0x08) = 15; // 12 MHz / (2 * 15) = 400 kHz, including data reads.

    if (!update_clock())
        return false;

    io(0x10) = 1;

    if (!update_clock())
        return false;

    delay_ms(10);

    if (io(0x50) & 1)
        return fail(Error::NoCard, 0);

    if (!command(0, 0, 1u << 15))
        return false;

    if (!command(8, 0x1aa, response | crc))
        return false;

    if ((io(0x30) & 0xfff) != 0x1aa)
        return fail(Error::Unsupported, io(0x30));

    unsigned attempts = 0;

    for (;;) {
        if (!r1(55, 0) || !command(41, 0x40100000, response))
            return false;

        if (io(0x30) & (1u << 31))
            break;

        if (++attempts >= 100)
            return fail(Error::Timeout, io(0x30));

        delay_ms(10);
    }

    if (!(io(0x30) & (1u << 30)))
        return fail(Error::Unsupported, io(0x30)); // SDSC intentionally not implemented.

    if (!command(2, 0, response | crc | (1u << 7)) || !command(3, 0, response | crc))
        return false;

    if (io(0x30) & 0xe000u)
        return fail(Error::Response, io(0x30));

    rca = io(0x30) & 0xffff0000u;

    if (!rca)
        return fail(Error::Response, io(0x30));

    if (!command(9, rca, response | crc | (1u << 7)))
        return false;

    if ((io(0x3c) >> 30) != 1)
        return fail(Error::Unsupported, io(0x3c));

    // CSD v2 bits 69..48; RESP0 holds bits 31..0, as in Mayhem mmcsd.c.

    const uint32_t size = ((io(0x38) & 63u) << 16) | (io(0x34) >> 16);
    const uint64_t sectors = uint64_t(size + 1) * 1024;

    if (sectors > 0xffffffffu)
        return fail(Error::Unsupported, size);

    if (!r1(7, rca) || !clear(0x48, 1u << 9))
        return false;

    state.sectors = uint32_t(sectors);
    return true;
}

bool read(uint32_t sector, uint8_t *buffer) noexcept {
    state.error = Error::None;
    state.detail = 0;

    if (!buffer || sector >= state.sectors)
        return fail(Error::Range, sector);

    if (io(0x50) & 1)
        return fail(Error::NoCard, 0);

    if (!clear(0x48, (1u << 9) | (1u << 10)))
        return false;

    io(0) = 2;

    if (!clear(0, 2))
        return false;

    io(0x1c) = 512;
    io(0x20) = 512;

    if (!r1(17, sector, 1u << 9))
        return false;


    const uint32_t start = cycle_count();
    unsigned       words = 0;

    for (;;) {
        const uint32_t bits = io(0x44);

        if (bits & (command_errors | data_errors))
            return fail(Error::Data, bits);

        unsigned available = (io(0x48) >> 17) & 0x1fff;

        while (available-- && words < 128) {
            const uint32_t value = io(0x100);

            for (unsigned byte = 0; byte < 4; ++byte)
                buffer[words * 4 + byte] = uint8_t(value >> (byte * 8));
            ++words;
        }

        if ((bits & (1u << 3)) && words == 128) {
            io(0x44) = 0xffffffffu;
            return true;
        }

        if (expired(start, 250))
            return fail(Error::Timeout, bits);
    }
}

const Status &status() noexcept {
    return state;
}

const char *error_text() noexcept {
    switch (state.error) {
        case Error::None:
            return "Ready";

        case Error::NoCard:
            return "No SD card";

        case Error::Timeout:
            return "SD timeout";

        case Error::Controller:
            return "SD command error";

        case Error::Response:
            return "Card response error";

        case Error::Unsupported:
            return "Need SDHC / SDXC";

        case Error::Range:
            return "Sector out of range";

        case Error::Data:
            return "SD read error";
    }
    return "SD error";
}

}
