/* Codec/PLL sequences derived from local Mayhem fd78b3b159f108d866931038dfdb2c6832ea447f:
 * wm8731.*, ak4951.*, audio.cpp, clock_manager.cpp, board.cpp, i2s.hpp.
 * Copyright (C) 2014, 2017 Jared Boone, ShareBrained Technology, Inc.
 * GPL-2.0-or-later; see licenses/GPL-2.0.txt. No RF clocks are enabled here.
 */

#include "audio.hpp"
#include "lcd.hpp"
#include "platform/lpc4320/platform.hpp"
#include "platform/lpc4320/i2c_start.hpp"

namespace portaos::audio {

namespace {

constexpr uintptr_t bus = 0x400a1000, i2s = 0x400a2000;
int32_t             codec;
bool                clocks, audio_clock, i2s_ready;

bool state(uint32_t expected) {
    const uint32_t start = cycle_count();

    while (!(reg(bus) & 8))
        if (cycle_count() - start > 200 * 10000)
            return false;

    return (reg(bus + 4) & 0xf8) == expected;
}

bool start(uint8_t address, bool repeated = false) {
    i2c_start_condition(reg(bus), reg(bus + 0x18), repeated);

    if (!state(repeated ? 0x10 : 8))
        return false;

    reg(bus + 0x18) = 32;
    reg(bus + 8) = address;
    reg(bus + 0x18) = 8;
    return state((address & 1) ? 0x40 : 0x18);
}

bool send(uint8_t value) {
    reg(bus + 8) = value;
    reg(bus + 0x18) = 8;
    return state(0x28);
}

bool finish(bool ok) {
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

bool wm(uint8_t address, uint16_t value) {
    const uint16_t word = (uint16_t(address) << 9) | value;

    return finish(start(0x34) && send(word >> 8) && send(word));
}

bool ak(uint8_t address, uint8_t value) {
    return finish(start(0x24) && send(address) && send(value));
}

bool ak_read(uint8_t address, uint8_t &value) {
    bool ok = start(0x24) && send(address) && start(0x25, true);

    if (ok) {
        reg(bus + 0x18) = 8 | 4;
        ok = state(0x58);
        value = reg(bus + 8);
    }

    return finish(ok);
}

bool clock_start() {
    // PLL0AUDIO from existing 40 MHz GP_CLKIN, 12.288 MHz /2 = 6.144 MHz.
    reg(0x40050030) = 0x04006801;
    reg(0x40050034) = 30542;
    reg(0x40050038) = 31 | (45 << 12);
    reg(0x4005003c) = 0;
    reg(0x40050030) &= ~1u;
    clocks = true;

    const uint32_t begin = cycle_count();

    while (!(reg(0x4005002c) & 1))
        if (cycle_count() - begin > 200 * 100000)
            return false;

    reg(0x40050030) |= 16;
    reg(0x40050054) = 0x08000804; // IDIVD=PLL0AUDIO/2.
    reg(0x400500c0) = 0x0f000800; // BASE_AUDIO=IDIVD.
    audio_clock = true;
    reg(0x40052100) = 1;  // CCU2 CLK_AUDIO, direct write on restart.
    reg(0x40051218) |= 1; // APB1 I2S, retaining the existing I2C bus clock.
    reg(0x40053104) = (1u << 20) | ~reg(0x40053154);

    const uint32_t reset_begin = cycle_count();

    while (!(reg(0x40053154) & (1u << 20)))
        if (cycle_count() - reset_begin > 200 * 10000)
            return false;

    i2s_ready = true;
    reg(0x40086180) = 0x42; // P3_0 SCK, function 2, input feedback.
    reg(0x40086184) = 0x40; // P3_1 WS, function 0, input feedback.
    reg(0x40086188) = 0;    // P3_2 TX SDA, function 0.
    reg(0x40086c08) = 0x1e; // CLK2 MCLK, function 6.
    reg(0x4004312c) = (reg(0x4004312c) & ~(3u << 12)) | (1u << 12);
    reg(i2s) = 0x83d9;    // 16-bit stereo, halfperiod 15, stop/reset/mute.
    reg(i2s + 4) = 0x3d9; // RX stopped/reset; never capture microphone.
    reg(i2s + 0x14) = 0;
    reg(i2s + 0x18) = 0;
    reg(i2s + 0x1c) = 0;
    reg(i2s + 0x20) = 0;
    reg(i2s + 0x28) = 7;
    reg(i2s + 0x30) = 9; // BASE_AUDIO, MCLK output.
    reg(i2s) = 0x83c9;   // Release FIFO reset, remain stopped/muted.
    return true;
}

}

bool volume(uint32_t level) noexcept {
    if (!codec || level > 10)
        return false;

    // Both channels. Level 0 is an explicit mute, not merely low volume.

    if (codec == 1)
        return wm(2, 0x100 | (level ? 61 + 6 * level : 0));

    const uint8_t value = level ? 12 * (10 - level) : 255;

    return ak(0x13, value) && ak(0x14, value);
}

void shutdown() noexcept {
    if (codec == 1) {
        wm(2, 0x100);
        wm(5, 8);
        wm(6, 0xff);
    }

    // AK reset reliably mutes even after a failed I2C transaction.

    lcd::audio_reset(true);
    codec = 0;

    if (i2s_ready) {
        reg(i2s) = 0x83d9;
        reg(i2s + 0x18) = 0;
        i2s_ready = false;
    }

    // CCU registers need the upstream clock. Disable the branch before its
    // base/PLL, using separate AUTO and RUN writes (UM10503 13.5.3).
    // PLL-lock failure never enabled this branch and must not access it.

    if (audio_clock) {
        reg(0x40052100) = 3;
        reg(0x40052100) = 2;
        asm volatile("dsb" ::: "memory");
        audio_clock = false;
    }

    if (clocks) {
        reg(0x400500c0) |= 1;
        reg(0x40050030) = (reg(0x40050030) & ~16u) | 1;
        clocks = false;
    }
}

int32_t prepare() noexcept {
    if (codec)
        return codec;

    lcd::audio_reset(true);
    delay_us(10);
    lcd::audio_reset(false);
    delay_ms(2);

    if (wm(15, 0))
        codec = 1;
    else {
        uint8_t value = 0;

        // AK has no chip ID: verify a writable interface register by readback.

        if (ak(0, 0) && ak(5, 3) && ak_read(5, value) && value == 3)
            codec = 2;
    }

    if (!codec) {
        shutdown();
        return -1;
    }

    if (!clock_start()) {
        shutdown();
        return -2;
    }

    bool ok;

    if (codec == 1) {
        // Output only: ADC/mic/line input off, I2S slave, DAC path.

        ok = wm(6, 0x67) && wm(7, 2) && wm(5, 0) && wm(4, 0x12) && wm(9, 1) && volume(0);
    } else {
        // External-clock slave, same rate control as Mayhem audio::set_rate.

        ok = ak(1, 0) && ak(5, 3) && ak(6, 0x0b) && ak(0, 0x40) && ak(0x12, 0x80) &&
             ak(3, 0x40) && ak(4, 0) && ak(0x1d, 2) && volume(0);
        delay_ms(2);
        ok = ok && ak(0, 0x44) && ak(1, 0x32) && ak(2, 0x20);
        delay_ms(35);
        ok = ok && ak(2, 0xa0); // Speaker power save off; DAC feeds HP and speaker.
    }

    if (!ok) {
        shutdown();
        return -3;
    }

    return codec;
}

}
