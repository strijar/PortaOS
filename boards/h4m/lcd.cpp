/* LCD bus and initialization adapted from PortaPack Mayhem:
 * firmware/common/portapack_io.cpp/.hpp and lcd_ili9341.cpp,
 * commit fd78b3b159f108d866931038dfdb2c6832ea447f.
 * Copyright (C) 2014 Jared Boone, ShareBrained Technology, Inc.
 * Copyright (C) 2016 Furrtek
 * Copyright (C) 2024 zxkmm
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2, or (at your option)
 * any later version.
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 * See licenses/GPL-2.0.txt for the license text.
 */

#include "lcd.hpp"
#include "platform/lpc4320/platform.hpp"
#include "platform/lpc4320/interrupts.hpp"
#include <cstddef>
#include <initializer_list>
#include <cstring>

namespace portaos::lcd {

namespace {

constexpr uintptr_t gpio = 0x400f4000;
constexpr uint32_t  data_mask = 0xff00;
uint8_t             control = 0x03; // LCD/audio reset; SYSOFF=0, REF_EN=0, backlight=0.

void pin(unsigned port, unsigned bit, bool high) noexcept {
    reg(gpio + (high ? 0x2200 : 0x2280) + 4 * port) = 1u << bit;
}

void scu(unsigned group, unsigned pin_number, unsigned mode) noexcept {
    // No pull-up/down, input buffer enabled; Mayhem portapack pin setup.

    reg(0x40086000 + group * 0x80 + pin_number * 4) = mode | 0x50;
}

void direction(bool read) noexcept {
    if (read) {
        reg(gpio + 0x200c) &= ~data_mask;
        pin(1, 13, true);
    } else {
        pin(1, 13, false);
        reg(gpio + 0x200c) |= data_mask;
    }
}

void byte(uint8_t value) noexcept {
    reg(gpio + 0x218c) = uint32_t(value) << 8;
}

void command(uint8_t value) noexcept {
    InterruptGuard guard;

    byte(0);
    direction(false);
    pin(5, 1, false);
    delay_us(1);
    pin(1, 10, false);
    byte(value);
    delay_us(1);
    pin(1, 10, true);
    pin(5, 1, true);
}

void send(uint8_t cmd, std::initializer_list<uint8_t> data = {}) noexcept {
    command(cmd);

    for (uint8_t value : data)
        pixel(value);
}

void write_control() noexcept {
    InterruptGuard guard;

    byte(control);
    direction(false);
    pin(5, 1, true);
    delay_us(1);
    pin(5, 0, false);
    delay_us(1);
    pin(5, 0, true);
}

uint16_t read_word() noexcept {
    InterruptGuard guard;

    direction(true);
    pin(5, 4, false);
    delay_us(1);

    const uint16_t high = (reg(gpio + 0x218c) >> 8) & 0xff;

    pin(5, 4, true);
    delay_us(1);

    const uint16_t low = (reg(gpio + 0x218c) >> 8) & 0xff;

    return uint16_t(high << 8) | low;
}

uint32_t status() noexcept {
    command(0x09);
    read_word(); // Dummy read, as in Mayhem lcd_read_display_status.

    uint32_t value = 0;

    for (unsigned i = 0; i < 4; ++i)
        value = (value << 8) | (read_word() & 0xff);

    return value;
}

// Mayhem lcd_write_data: latch high byte, then pass through low byte.
// Preserve the tested 12 MHz NOP delays when using 96 MHz: >=83/250 ns.

inline __attribute__((always_inline)) void write_pixel(uint16_t value) noexcept {
    InterruptGuard guard;

    *reinterpret_cast<volatile uint32_t *>(gpio + 0x218c) = value;
    asm volatile(".rept %c0\n nop\n .endr" ::"i"((core_mhz + 11) / 12) : "memory");
    *reinterpret_cast<volatile uint32_t *>(gpio + 0x2284) = 1u << 10;
    *reinterpret_cast<volatile uint32_t *>(gpio + 0x218c) = uint32_t(value) << 8;
    asm volatile(".rept %c0\n nop\n .endr" ::"i"(core_mhz / 4) : "memory");
    *reinterpret_cast<volatile uint32_t *>(gpio + 0x2204) = 1u << 10;
}

}

void pixel(uint16_t value) noexcept {
    write_pixel(value);
}

void pixels(const uint8_t *rgb565, size_t count) noexcept {
    while (count--) {
        uint16_t value;

        std::memcpy(&value, rgb565, sizeof(value));
        write_pixel(value);
        rgb565 += sizeof(value);
    }
}

bool init() noexcept {
    // This target is only for the owner's pre-r6 HackRF One, not r9/PRALINE.
    // RF analog power OFF (active low VAA_EN on P5_0/GPIO2[9]).

    pin(2, 9, true);
    reg(gpio + 0x2008) |= 1u << 9;
    scu(5, 0, 0);

    reg(gpio + 0x200c) &= ~data_mask;
    reg(gpio + 0x208c) = ~data_mask;
    pin(1, 13, true);
    pin(1, 10, true);
    pin(5, 0, true);
    pin(5, 1, false);
    pin(5, 4, true);
    reg(gpio + 0x2004) |= (1u << 13) | (1u << 10);
    reg(gpio + 0x2014) |= (1u << 0) | (1u << 1) | (1u << 4);
    scu(2, 0, 4);
    scu(2, 1, 4);
    scu(2, 4, 4);

    // Match Mayhem: disable the input glitch filter on LCD_RDX.

    reg(0x40086110) |= 1u << 7;
    scu(2, 9, 0);
    scu(2, 13, 0);

    for (unsigned bit = 0; bit < 8; ++bit)
        scu(7, bit, 0);

    // Keep SYSOFF=0 throughout. Existing PortaPack CPLD firmware is required.

    control = 0x02;
    write_control();
    delay_ms(1);
    control = 0x03;
    write_control();
    delay_ms(10);
    control = 0x02;
    write_control();
    delay_ms(120);

    const uint32_t before = status();

    if (before == 0 || before == 0xffffffff)
        return false;

    send(0xcf, { 0x00, 0xd9, 0x30 });
    send(0xed, { 0x64, 0x03, 0x12, 0x81 });
    send(0xe8, { 0x85, 0x10, 0x78 });
    send(0xcb, { 0x39, 0x2c, 0x00, 0x34, 0x02 });
    send(0xf7, { 0x20 });
    send(0xea, { 0x00, 0x00 });
    send(0xb1, { 0x00, 0x1b });
    send(0xb5, { 0x02, 0x02, 0x0a, 0x14 });
    send(0xb6, { 0x0a, 0xa2, 0x27, 0x00 });
    send(0xc0, { 0x1b });
    send(0xc1, { 0x12 });
    send(0xc5, { 0x32, 0x3c });
    send(0xc7, { PORTAOS_LCD_IPS ? uint8_t(0xc0) : uint8_t(0x9b) });
    send(0x36, { 0xd8 }); // Portrait MY|MX|ML|BGR.
    send(0x3a, { 0x55 }); // RGB565.
    send(0xf6, { 0x01, 0x30, 0x00 });
    send(0xf2, { 0x00 });
    send(0x26, { 0x01 });

    if (PORTAOS_LCD_IPS) {
        send(0xe0, { 0x0f, 0x2a, 0x28, 0x08, 0x0e, 0x08, 0x54, 0xa9, 0x43, 0x0a, 0x0f, 0x00, 0x00, 0x00, 0x00 });
        send(0xe1, { 0x00, 0x15, 0x17, 0x07, 0x11, 0x06, 0x2b, 0x56, 0x3c, 0x05, 0x10, 0x0f, 0x3f, 0x3f, 0x0f });
        send(0x21);
    } else {
        send(0xe0, { 0x0f, 0x1d, 0x19, 0x0e, 0x10, 0x07, 0x4c, 0x63, 0x3f, 0x03, 0x0d, 0x00, 0x26, 0x24, 0x04 });
        send(0xe1, { 0x00, 0x1c, 0x1f, 0x02, 0x0f, 0x03, 0x35, 0x25, 0x47, 0x04, 0x0c, 0x0b, 0x29, 0x2f, 0x05 });
    }

    send(0x11);
    delay_ms(120);
    send(0x29);
    delay_ms(10);

    const uint32_t after = status();

    return after != 0 && after != 0xffffffff;
}

void window(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2) noexcept {
    send(0x2a, { uint8_t(x1 >> 8), uint8_t(x1), uint8_t(x2 >> 8), uint8_t(x2) });
    send(0x2b, { uint8_t(y1 >> 8), uint8_t(y1), uint8_t(y2 >> 8), uint8_t(y2) });
    command(0x2c);
}

void audio_reset(bool active) noexcept {
    InterruptGuard guard;

    control = uint8_t((control & ~2u) | (active ? 2 : 0));
    write_control();
}

void backlight(bool enabled) noexcept {
    control = uint8_t((control & 0x7b) | (enabled ? 0x80 : 0));
    write_control();
}

uint8_t read_controls() noexcept {
    InterruptGuard guard;
    const uint8_t  saved_data = reg(gpio + 0x218c) >> 8;
    const bool     saved_addr = (reg(gpio + 0x2114) & (1u << 1)) != 0;
    const bool     saved_dir = (reg(gpio + 0x2104) & (1u << 13)) != 0;

    // Mayhem IO::io_update: STB low selects switches; rising STB at ADDR=0
    // writes touch control. Zero keeps all four touch electrodes high-Z.

    pin(5, 0, false);
    direction(true);
    pin(5, 1, false);
    delay_us(1);

    const uint8_t raw = reg(gpio + 0x218c) >> 8;

    byte(0);
    direction(false);
    delay_us(1);
    pin(5, 0, true);
    byte(saved_data);

    if (saved_dir)
        direction(true);

    pin(5, 1, saved_addr);
    return raw & 0x7f;
}

void color_bars() noexcept {
    constexpr uint16_t colors[] = { 0xf800, 0x07e0, 0x001f, 0xffff };

    for (unsigned band = 0; band < 4; ++band) {
        window(0, band * 80, 239, band * 80 + 79);

        for (unsigned i = 0; i < 240 * 80; ++i)
            pixel(colors[band]);
    }
}

}
