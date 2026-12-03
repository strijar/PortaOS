/*
 * Copyright (C) 2014 Jared Boone, ShareBrained Technology, Inc.
 *
 * This file is part of PortaPack.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2, or (at your option)
 * any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; see the file COPYING.  If not, write to
 * the Free Software Foundation, Inc., 51 Franklin Street,
 * Boston, MA 02110-1301, USA.
 */

// Adapted for PortaOS from local Mayhem fd78b3b159f108d866931038dfdb2c6832ea447f.
// Only the pre-r6 RX initialization/gain/filter/PLL sequence is retained.

#include "max2837.hpp"
#include "rf_bus.hpp"

namespace portaos::max2837 {

namespace {

bool ready;

// max2837.hpp initial_register_values plus MAX2837::init() overrides.
// Packed explicitly; no compiler-dependent bitfields or mutable 32-word map.

constexpr uint16_t initial[] = {
    0x150, // 0: rxrf_1
    0x002, // 1: rxrf_2
    0x105, // 2: lpf_1
    0x1b9, // 3: lpf_2
    0x03a, // 4: lpf_3_vga_1
    0x08a, // 5: vga_2
    0x146, // 6: vga_3_rx_top
    0x000, // 7: temp_sense
    0x083, // 8: rx_top_rx_bias
    0x018, // 9: rx_top
    0x058, // 10: tx_top_1
    0x016, // 11: tx_top_2
    0x24f, // 12: hpfsm_1
    0x150, // 13: hpfsm_2
    0x1d5, // 14: hpfsm_3
    0x081, // 15: hpfsm_4
    0x01d, // 16: spi_en
    0x155, // 17: syn_fr_div_1
    0x155, // 18: syn_fr_div_2
    0x153, // 19: syn_int_div
    0x241, // 20: syn_cfg_1
    0x02d, // 21: syn_cfg_2
    0x1a9, // 22: vas_cfg
    0x24f, // 23: lo_misc
    0x100, // 24: xtal_cfg
    0x100, // 25: vco_cfg
    0x3c2, // 26: lo_gen
    0x3e3, // 27: pa_drv_pa_dac
    0x0c0, // 28: pa_dac
    0x003, // 29: tx_gain
    0x080, // 30: tx_lo_iq
    0x000, // 31: tx_dc_corr
};

bool checked(uint8_t address, uint16_t value) noexcept {
    uint16_t actual;

    return rf_bus::max_write(address, value) && rf_bus::max_read(address, actual) && actual == value;
}

bool failed() noexcept {
    ready = false;
    rf_bus::max_shutdown();
    return false;
}

}

void invalidate() noexcept {
    ready = false;
}

int32_t initialize() noexcept {
    ready = false;
    rf_bus::max_shutdown();

    for (unsigned i = 0; i < 32; ++i)
        if (!rf_bus::max_write(i, initial[i])) {
            failed();
            return -100 - int32_t(i);
        }

    // Verify stable configuration registers, not temperature/status outputs.
    // Distinct nonzero values reject a floating all-zero/all-one SPI input.
    // HackRF common/max2837.c skips registers 1,25,27,30,31 for readback.
    // Register 1 must not be compared even though we write its LNA setting.

    constexpr uint8_t verify[] = { 0, 2, 4, 5, 6, 8, 9, 14, 16, 19, 29 };

    for (const uint8_t address : verify) {
        uint16_t actual;

        if (!rf_bus::max_read(address, actual)) {
            failed();
            return -200 - address;
        }

        if (actual != initial[address]) {
            failed();
            return -300 - address;
        }
    }

    if (!rf_bus::max_rx(false)) {
        failed();
        return -400;
    }

    ready = true;
    return 0;
}

bool configure(uint32_t lo_hz, unsigned lna_db, unsigned vga_db) noexcept {
    if (!ready || lo_hz < 2300000000u || lo_hz > 2700000000u ||
        lna_db > 40 || lna_db % 8 || vga_db > 62 || vga_db % 2)
        return false;

    if (!rf_bus::max_rx(false))
        return failed();

    // 40 MHz reference / (4/3), as in Mayhem; low fractional word commits PLL.

    constexpr uint8_t lna[] = { 7, 3, 6, 2, 4, 0 };
    const unsigned    band = lo_hz < 2400000000u ? 0 : lo_hz < 2500000000u ? 1
                                                   : lo_hz < 2600000000u   ? 2
                                                                           : 3;
    const uint64_t    divider = (uint64_t(lo_hz) << 20) / 30000000u;

    if (!checked(0, initial[0] | (band >= 2 ? 0x200 : 0)) ||
        !rf_bus::max_write(1, (initial[1] & ~0x1cu) | (lna[lna_db / 8] << 2)) ||
        !checked(5, (initial[5] & ~0x1fu) | (31 ^ (vga_db / 2))) ||
        !checked(2, initial[2]) ||
        !checked(6, initial[6] | 0x200) || !checked(6, initial[6]) ||
        !checked(18, (divider >> 10) & 0x3ff) ||
        !checked(19, (band << 8) | (divider >> 20)) ||
        !checked(17, divider & 0x3ff))
        return failed();

    return true;
}

}
