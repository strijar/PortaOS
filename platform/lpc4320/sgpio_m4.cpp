/* Pre-r6 RX SGPIO derived from Mayhem fd78b3b159f108d866931038dfdb2c6832ea447f:
 * common/baseband_sgpio.cpp, gpio.hpp, PORTAPACK_APPLICATION/board.cpp.
 * Copyright (C) 2014 Jared Boone, ShareBrained Technology, Inc.
 * GPL-2.0-or-later; see licenses/GPL-2.0.txt.
 */

#include "sgpio_m4.hpp"
#include "rx_dma_m4.hpp"
#include "rx_worker_m4.hpp"
#include "platform.hpp"
#include "core_link.hpp"

extern "C" {
#include "sgpio.h"
#include "gpio_lpc.h"

// These C functions only access registers and cannot throw. Annotate the
// boundary without changing upstream headers or disabling C++ exceptions.

void sgpio_set_slice_mode(sgpio_config_t *, bool) __attribute__((nothrow));
void sgpio_configure(sgpio_config_t *, sgpio_direction_t) __attribute__((nothrow));
void sgpio_cpld_stream_enable(sgpio_config_t *) __attribute__((nothrow));
void sgpio_cpld_stream_disable(sgpio_config_t *) __attribute__((nothrow));
void sgpio_cpld_set_mixer_invert(sgpio_config_t *, uint_fast8_t) __attribute__((nothrow));
}

namespace portaos {

namespace {

constexpr uintptr_t sgpio = 0x40101000, branch = 0x40051718, base = 0x40050064;
constexpr uint32_t  disable = 1u << 10, direction = 1u << 11;
constexpr uint32_t  slices = (1u << 0) | (1u << 3) | (1u << 7);
const gpio          q_invert = { 1u << 13, GPIO_LPC_PORT(0), GPIO_LPC_W(0, 13) };
bool                owned;

// SCU function/fast/input/no-filter, copied from the pre-r6 board pin map.
// SGPIO12 Q_INVERT belongs to M0 RF; pre-r6 HOST_SYNC_EN is set below.

struct Pin {
    uint16_t offset;
    uint8_t  function;
};

constexpr Pin pins[] = {
    { 0x000, 3 },
    { 0x004, 3 },
    { 0x0bc, 2 },
    { 0x0c0, 2 },
    { 0x30c, 2 },
    { 0x318, 2 },
    { 0x108, 0 },
    { 0x080, 6 },
    { 0x498, 6 },
    { 0x20c, 7 },
    { 0x0b8, 6 },
    { 0x0c4, 6 }
};

bool wait(uintptr_t address, uint32_t mask, uint32_t expected) noexcept {
    const uint32_t begin = reg(0x40084008);

    while ((reg(address) & mask) != expected)
        if (reg(0x40084008) - begin > 200 * 10000)
            return false;

    return true;
}

bool pause() noexcept {
    sgpio_cpld_stream_disable(&sgpio_config);
    asm volatile("dsb" ::: "memory");
    reg(sgpio + 0x21c) = 0;
    asm volatile("dsb" ::: "memory");

    return reg(sgpio + 0x21c) == 0 && reg(sgpio + 0x214) == disable;
}

// A finite capture probe before DMA: discard samples, never publish them.
// Two fresh exchange events exclude an inherited sticky status bit.

bool capture_probe() noexcept {
    sgpio_cpld_stream_enable(&sgpio_config);
    asm volatile("dsb" ::: "memory");

    for (unsigned pass = 0; pass < 2; ++pass) {
        reg(sgpio + 0xf10) = 0x81;
        reg(sgpio + 0xf30) = 0x81;
        asm volatile("dsb" ::: "memory");

        const uint32_t begin = reg(0x40084008);

        while ((reg(sgpio + 0xf2c) & 0x81) != 0x81) {
            if (reg(0x40084008) - begin <= 200 * 1000)
                continue;

            auto &link = core_link();

            link.audio[0] = reg(sgpio + 0xf0c); // Shift events, slices A/H.
            link.audio[1] = reg(sgpio + 0xf2c); // Exchange events, slices A/H.
            link.audio[2] = reg(sgpio + 0x210); // Physical clock/capture/request pins.
            link.audio[3] = (reg(sgpio + 0x1c0) & 0xff) | ((reg(sgpio + 0x1dc) & 0xff) << 8);
            sgpio_cpld_stream_disable(&sgpio_config);
            return false;
        }
    }

    sgpio_cpld_stream_disable(&sgpio_config);

    // Reset partial words/positions after discarding the probe samples.

    sgpio_configure(&sgpio_config, SGPIO_DIRECTION_RX);

    for (unsigned i = 0; i < 4; ++i)
        reg(sgpio + 0xf10 + i * 0x20) = 0xffff;

    return true;
}

int32_t prepare() noexcept {
    if (owned || !rx_dma_idle())
        return -1;

    // Use the same IDIVC source as the established 200 MHz M4 profile.

    if ((reg(0x4005006c) & 0x1f000001) != 0x0e000000)
        return -7;

    if (reg(branch + 4) & 1) {
        if (reg(sgpio + 0x21c))
            return -1;
    }

    // An enabled base with a different source can be inherited at startup.
    // Capture is idle above; select our established IDIVC with AUTOBLOCK.

    reg(base) = 0x0e000800;

    if (!(reg(branch + 4) & 1)) {
        reg(branch) = 2;
        reg(branch) = 3;
    }

    if (!wait(branch + 4, 1, 1))
        return -8; // No SGPIO register or pin access before clock acknowledgement.

    if (reg(sgpio + 0x21c))
        return -1; // Never reset an inherited running capture.

    reg(0x40053104) = (1u << 25) | ~reg(0x40053154);

    if (!wait(0x40053154, 1u << 25, 1u << 25))
        return -9;

    // Program safe output values before routing control pins to SGPIO.

    reg(sgpio + 0x21c) = 0;
    reg(sgpio + 0x218) = 0;
    reg(sgpio + 0x214) = disable;

    // M0 has already selected Q inversion for the RF tuning. Preserve it;
    // M0 does not change RF configuration until M4 acknowledges Stop/park.

    sgpio_config.gpio_q_invert = &q_invert;
    sgpio_cpld_set_mixer_invert(&sgpio_config, reg(0x400f5034) != 0);
    sgpio_set_slice_mode(&sgpio_config, false);
    sgpio_configure(&sgpio_config, SGPIO_DIRECTION_RX);

    // Pre-r6 board.cpp: P4_8 GPIO5[12] input with pull-down disables
    // external synchronization. An inherited high HOST_SYNC_EN otherwise
    // gates HOST_CAPTURE until an external edge, even with DMA armed.

    reg(0x400f6294) = 1u << 12;     // GPIO5 CLR: latch low without changing peers.
    reg(0x400f6014) &= ~(1u << 12); // GPIO5 DIR: input.
    reg(0x40086220) = 0x1f;         // P4_8 FUNC7, EPD=1, EPUN=1 (Mayhem pre-r6).

    // Route DISABLE first; data bus stays input throughout the transition.

    reg(0x40086000 + pins[10].offset) = 0xf0 | pins[10].function;
    reg(0x40086000 + pins[11].offset) = 0xf0 | pins[11].function;

    for (unsigned i = 0; i < 10; ++i)
        reg(0x40086000 + pins[i].offset) = 0xf0 | pins[i].function;

    // No SGPIO ISR: slice H feeds the internal GPDMA request.

    for (unsigned i = 0; i < 4; ++i) {
        reg(sgpio + 0xf00 + i * 0x20) = 0xffff;
        reg(sgpio + 0xf10 + i * 0x20) = 0xffff;
    }

    owned = true;
    return 0;
}

}

bool sgpio_idle() noexcept {
    return !owned;
}

int32_t rx_start(uint32_t *ring) noexcept {
    uint32_t ipsr;

    asm volatile("mrs %0, ipsr" : "=r"(ipsr));

    if (ipsr)
        return -1;

    const int32_t result = prepare();

    if (result) {
        if (sgpio_idle() && rx_dma_idle())
            rx_worker_clear();

        return result;
    }

    if (!capture_probe()) {
        rx_worker_clear();

        if (pause())
            owned = false;

        return -13;
    }

    // Mayhem configures/enables the slice counters before arming DMA.
    // HOST_DISABLE stays asserted until DMA is ready to accept the stream.

    asm volatile("dsb" ::: "memory");

    const int32_t armed = rx_dma_start(ring);

    if (armed) {
        rx_worker_clear();

        // A failed DMA probe may still own an unfinished bus transaction.

        if (rx_dma_idle() && pause())
            owned = false;

        return armed;
    }

    sgpio_cpld_stream_enable(&sgpio_config);
    asm volatile("dsb" ::: "memory");

    if (reg(sgpio + 0x21c) != slices || reg(sgpio + 0x214) != 0 || reg(sgpio + 0x218) != (disable | direction | (1u << 14))) {
        rx_stop();
        return -10;
    }

    return 0;
}

int32_t rx_stop() noexcept {
    uint32_t ipsr;

    asm volatile("mrs %0, ipsr" : "=r"(ipsr));

    if (ipsr)
        return -1;

    rx_worker_clear();

    // Keep SGPIO running until DMA has completed/aborted its last AHB access.
    // Mayhem BasebandThread also disables DMA before streaming_disable().

    const int32_t result = rx_dma_stop();

    if (result)
        return result; // Retain SGPIO ownership and clocks if DMA is still active.

    const bool paused = !owned || pause();

    if (paused)
        owned = false;

    return paused ? 0 : -6;
}

}
