/* Pre-r6 RF power and SSP1 derived from local Mayhem
 * fd78b3b159f108d866931038dfdb2c6832ea447f: common/gpio.cpp, gpio.hpp,
 * application/radio.cpp, hw/max5864.*, hw/max2837.cpp and LPC43xx spi_lld.c.
 * Copyright (C) 2014 Jared Boone, ShareBrained Technology, Inc.
 * Copyright (C) 2026 Pezsma
 * GPL-2.0-or-later; see licenses/GPL-2.0.txt.
 */
#include "rf_bus.hpp"
#include "max2837.hpp"
#include "rffc5072.hpp"
#include "sample_clock.hpp"
#include "platform/lpc4320/platform.hpp"
#include "platform/lpc4320/interrupts.hpp"

namespace portaos::rf_bus {

namespace {

constexpr uintptr_t gpio = 0x400f4000, ssp = 0x400c5000, pwm = 0x400a0000;
bool                owned, spi_ready, pwm_clock, tuned;

void pin(unsigned port, unsigned bit, bool high) noexcept {
    reg(gpio + (high ? 0x2200 : 0x2280) + port * 4) = 1u << bit;
}

void output(unsigned group, unsigned number, unsigned port, unsigned bit, bool high, unsigned mode = 0) noexcept {
    pin(port, bit, high);
    reg(gpio + 0x2000 + port * 4) |= 1u << bit;
    reg(0x40086000 + group * 0x80 + number * 4) = 0x10 | mode;
}

bool wait(uintptr_t address, uint32_t mask, uint32_t expected) noexcept {
    const uint32_t begin = cycle_count();

    while ((reg(address) & mask) != expected)
        if (cycle_count() - begin > 200 * 10000)
            return false;

    return true;
}

void delay_us(unsigned us) noexcept {
    const uint32_t begin = cycle_count();

    while (cycle_count() - begin < 200 * us) {
    }
}

bool branch(uintptr_t address) noexcept {
    reg(address) = 2;
    reg(address) = 3;
    return wait(address + 4, 1, 1);
}

bool power_on() noexcept {
    // Only borrow APB1 while I2C is idle and audio/RX DMA are stopped.
    constexpr uintptr_t apb1 = 0x40050080, i2c = 0x400a1000, clock = 0x40051208;
    const uint32_t      saved = reg(apb1);
    InterruptGuard      guard;

    if ((saved & 0x1f000001) != 0x01000000 || (reg(i2c) & 0x7c) != 0x40 ||
        (reg(0x4000201c) & 5))
        return false;

    reg(i2c + 0x18) = 64;
    reg(apb1) = 0x0e000800; // Existing IDIVC 200 MHz, no PLL changes.
    pwm_clock = true;

    // As with SSP1, an inherited running clock is not peripheral ownership.
    // Reset below precedes routing MCPWM to !VAA_ENABLE.
    bool ok = branch(clock);

    if (ok) {
        reg(0x40053104) = (1u << 6) | ~reg(0x40053154); // MCPWM reset 38.
        ok = wait(0x40053154, 1u << 6, 1u << 6);
    }

    if (ok) {
        // Mayhem: 256/2 at ~96 MHz. At 200 MHz use 512/4: 2.56 us,
        // initial low pulse 20 ns, same 1/128 duty, seven ramp steps.
        reg(pwm + 0x20) = 0;
        reg(pwm + 0x38) = 508;
        reg(pwm + 0x2c) = 512;
        reg(0x40086280) = 0x11; // P5_0 MCOB2, !VAA_ENABLE.
        reg(pwm + 4) = 1u << 16;

        for (unsigned on = 8; on <= 512; on *= 2) {
            delay_us(200);
            reg(pwm + 0x38) = 512 - on;
        }

        pin(2, 9, false);
        reg(0x40086280) = 0x10;
        reg(pwm + 8) = 1u << 16;
    }

    reg(clock) = 2;

    const bool clock_off = wait(clock + 4, 1, 0);

    pwm_clock = !clock_off;
    ok = clock_off && ok;
    reg(apb1) = saved;
    reg(i2c) = 64;

    if (!ok) {
        pin(2, 9, true);
        reg(0x40086280) = 0x10;
    }

    return ok;
}

bool transfer(bool max, uint16_t tx, uint16_t &rx) noexcept {
    if (!spi_ready || !wait(ssp + 0xc, 0x10, 0))
        return false;

    reg(ssp + 4) = 0;
    // 200 MHz / CPSR 2 / (SCR+1): 12.5 MHz MAX2837, 20 MHz MAX5864.
    reg(ssp) = max ? (7u << 8) | 15 : (4u << 8) | 7;
    reg(ssp + 4) = 2;

    for (unsigned i = 0; i < 8 && (reg(ssp + 0xc) & 4); ++i) {
        const uint32_t discarded = reg(ssp + 8);

        (void) discarded;
    }

    if (reg(ssp + 0xc) & 4)
        return false;

    pin(max ? 0 : 2, max ? 15 : 7, false);

    bool ok = wait(ssp + 0xc, 2, 2);

    if (ok) {
        reg(ssp + 8) = tx;
        ok = wait(ssp + 0xc, 4, 4);

        if (ok)
            rx = reg(ssp + 8);
    }

    ok = wait(ssp + 0xc, 0x10, 0) && ok;
    pin(max ? 0 : 2, max ? 15 : 7, true);
    return ok;
}

}

bool max_read(uint8_t address, uint16_t &value) noexcept {
    uint16_t received;

    if (address >= 32 || !transfer(true, 0x8000 | (uint16_t(address) << 10), received))
        return false;

    value = received & 0x3ff;
    return true;
}

bool max_write(uint8_t address, uint16_t value) noexcept {
    uint16_t ignored;

    return address < 32 && value < 1024 && transfer(true, (uint16_t(address) << 10) | value, ignored);
}

void max_shutdown() noexcept {
    pin(2, 4, false);
    pin(2, 5, false);
    pin(2, 6, false);
}

bool max_rx(bool receive) noexcept {
    if (!owned || !spi_ready)
        return false;

    pin(2, 4, false); // Never enable TX.
    pin(2, 5, receive);
    pin(2, 6, true);
    return true;
}

void mixer_hold_reset() noexcept {
    pin(2, 14, false);
}

bool mixer_reset() noexcept {
    if (!owned || !spi_ready)
        return false;

    pin(2, 13, true);
    mixer_hold_reset();
    delay_us(1);
    pin(2, 14, true);
    delay_us(5);
    return true;
}

bool mixer_transfer(bool read, uint8_t address, uint16_t &value) noexcept {
    if (!owned || !spi_ready || address > 31)
        return false;

    // Mayhem's three-wire protocol: 9 address bits, two turnaround clocks
    // on reads, 16 data bits, two idle clocks. Sample before rising edge.
    const auto bits = [](uint16_t out, unsigned count) {
        uint16_t in = 0;

        for (unsigned bit = count; bit; --bit) {
            pin(5, 6, false);
            pin(3, 3, (out >> (bit - 1)) & 1);
            delay_us(1);
            in = (in << 1) | ((reg(gpio + 0x210c) >> 3) & 1);
            pin(5, 6, true);
            delay_us(1);
        }

        return in;
    };

    pin(2, 13, false);
    reg(gpio + 0x200c) |= 8;
    bits((read ? 0x80 : 0) | address, 9);

    if (read) {
        reg(gpio + 0x200c) &= ~8u;
        bits(0, 2);
    }

    value = bits(value, 16);
    reg(gpio + 0x200c) &= ~8u;
    pin(2, 13, true);
    bits(0, 2);
    return true;
}

bool adc_receive(bool enable) noexcept {
    uint16_t ignored;

    return transfer(false, enable ? 2 : 0, ignored); // No TX/transceiver command.
}

bool stop() noexcept {
    if (!owned)
        return true;

    tuned = false;
    rffc5072::invalidate();
    mixer_hold_reset();
    pin(2, 13, false);
    pin(5, 6, false);
    pin(3, 3, false);
    max2837::invalidate();
    max_shutdown();

    if (spi_ready) {
        if (!adc_receive(false) || !wait(ssp + 0xc, 0x10, 0))
            return false;

        reg(ssp + 4) = 0;
        spi_ready = false;
    }

    if (pwm_clock) {
        reg(0x40051208) = 2;

        if (!wait(0x4005120c, 1, 0))
            return false;

        pwm_clock = false;
    }

    if (!sample_clock::stop())
        return false;

    // Hold control lines low before VAA off, avoiding back-power via CS.
    pin(0, 15, false);
    pin(2, 7, false);
    reg(0x40052600) = 2;
    reg(0x40051628) = 2;

    if (!wait(0x40052604, 1, 0) || !wait(0x4005162c, 1, 0))
        return false;

    reg(0x40050098) |= 1;
    pin(2, 9, true);
    owned = false;
    return true;
}

int32_t prepare() noexcept {
    if (owned)
        return -1;

    if (reg(0x4000201c) & 5)
        return -10; // RX/audio DMA must be stopped before RF reconfiguration.

    if ((reg(0x400f6008) & (1u << 9)) == 0)
        return -11; // Bootstrap must own !VAA_ENABLE as a GPIO output.

    // Assert shutdown pins and CS low before VAA to avoid powering the rail
    // through MAX2837 inputs. These are dedicated pre-r6 pins, not LCD bus.
    // Mayhem's initial Receive/Mid/bypass path, amplifiers off.
    output(6, 7, 5, 15, false, 4);
    output(2, 5, 5, 5, true, 4);
    output(6, 8, 5, 16, true, 4);
    output(5, 2, 2, 11, false);
    output(5, 3, 2, 12, true);
    output(1, 7, 1, 0, true);
    output(5, 1, 2, 10, false);
    output(4, 0, 2, 0, false);
    output(2, 10, 0, 14, true);
    output(5, 6, 2, 15, false);
    output(2, 11, 1, 11, false);
    output(6, 9, 3, 5, true);
    output(2, 12, 1, 12, true);
    output(4, 4, 2, 4, false);
    output(4, 5, 2, 5, false);
    output(4, 6, 2, 6, false);
    output(1, 20, 0, 15, false);
    output(5, 7, 2, 7, false);
    output(5, 0, 2, 9, true);
    output(5, 4, 2, 13, false); // RFFC5072 select/reset held low until VAA.
    output(5, 5, 2, 14, false);
    output(2, 6, 5, 6, false, 4);
    reg(gpio + 0x200c) &= ~8u;
    pin(3, 3, false);
    reg(0x40086310) = 0x50;      // P6_4 SDATA, input buffer, no pull.
    output(1, 18, 0, 13, false); // CPLD Q_INVERT, not SGPIO data.
    owned = true;

    // SSP1 clock RUN bits can be set after reset/USB firmware. They are not
    // ownership flags. Reset SSP1 with both clocks running, then disable its
    // engine/IRQ/DMA before VAA; do not inherit an old SPI transfer or mode.
    reg(0x40050098) = 0x0e000800;

    if (!branch(0x40051628) || !branch(0x40052600)) {
        stop();
        return -4;
    }

    reg(0x40053104) = (1u << 19) | ~reg(0x40053154);

    if (!wait(0x40053154, 1u << 19, 1u << 19)) {
        stop();
        return -4;
    }

    reg(ssp + 4) = 0;
    reg(ssp + 0x14) = reg(ssp + 0x24) = 0; // Polling, no SSP IRQ/DMA.
    reg(ssp + 0x20) = 3;
    reg(ssp + 0x10) = 2;

    if (!power_on()) {
        stop();
        return -2;
    }

    delay_us(1000);

    if (sample_clock::prepare()) {
        stop();
        return -3;
    }

    reg(0x4008608c) = 0x45; // P1_3 MISO, input, pull-up.
    reg(0x40086090) = 5;    // P1_4 MOSI.
    reg(0x400860cc) = 0xc1; // P1_19 SCK, input feedback, no filter.
    pin(0, 15, true);
    pin(2, 7, true);
    spi_ready = true;

    if (!adc_receive(false)) {
        stop();
        return -5;
    }

    const int32_t max_result = max2837::initialize();

    if (max_result) {
        stop();
        return max_result;
    }

    if (!rffc5072::initialize()) {
        stop();
        return -7;
    }

    return 0;
}

static bool tune_rx(uint32_t frequency, uint32_t lna_db, uint32_t vga_db) noexcept {
    // ReceiverModel offset -Fs/4. Low-band high-side mixer inverts spectrum;
    // CPLD Q_INVERT corrects it before DSP's e^(-j*pi*n/2) translation.

    const uint32_t analog = frequency - 614400;
    const uint32_t second = 2650000000u - analog / 7;
    const uint64_t first = uint64_t(analog) + second;

    return rffc5072::configure(first) && max2837::configure(second, lna_db, vga_db);
}

int32_t retune_rx(uint32_t frequency, uint32_t lna_db, uint32_t vga_db) noexcept {
    if (frequency < 100000000u || frequency > 1000000000u ||
        lna_db > 40 || lna_db % 8 || vga_db > 62 || vga_db % 2)
        return -8;

    if (!owned || !spi_ready || !tuned || !(reg(0x4000201c) & 1))
        return -10;

    // Same LO plan as prepare_rx. Keep ADC/sample clocks and SGPIO/DMA alive;
    // only the analog receivers enter standby during PLL programming.

    if (!tune_rx(frequency, lna_db, vga_db) || !max_rx(true)) {
        tuned = false;
        return -9; // Caller must park M4 before RF stop/clock shutdown.
    }

    return 0;
}

int32_t prepare_rx(uint32_t frequency, uint32_t lna_db, uint32_t vga_db) noexcept {
    // Initial DMR scope: VHF/UHF, fixed Fs=2.4576 MHz, RF amp/bias off.
    if (frequency < 100000000u || frequency > 1000000000u ||
        lna_db > 40 || lna_db % 8 || vga_db > 62 || vga_db % 2)
        return -8;

    const int32_t result = prepare();

    if (result)
        return result;

    if (!tune_rx(frequency, lna_db, vga_db)) {
        stop();
        return -9;
    }

    // Receive/Low, mixer inserted, LPF selected; TX/amps remain off.
    pin(5, 16, false);
    pin(2, 12, false);
    pin(1, 0, false);
    pin(2, 10, true);
    pin(2, 0, false);
    pin(0, 13, true);

    tuned = true;
    return 0; // MAX2837 standby, ADC shutdown; no IQ producer started.
}

bool enable_rx() noexcept {
    if (!owned || !spi_ready || !tuned || (reg(0x4000201c) & 5))
        return false;

    if (!max_rx(true) || !adc_receive(true)) {
        max_shutdown();
        tuned = false;
        return false;
    }

    return true;
}

}
