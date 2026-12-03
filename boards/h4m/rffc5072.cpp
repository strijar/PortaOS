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

#include "rffc5072.hpp"
#include "rf_bus.hpp"

namespace portaos::rffc5072 {

namespace {

bool ready;

// Explicit packing of Mayhem default_hackrf_one; no mutable register map.

constexpr uint16_t initial[] = {
    0xbefa, // 0: lf
    0x4064, // 1: xo
    0x9055, // 2: cal_time
    0x2d02, // 3: vco_ctrl
    0xacbf, // 4: ct_cal1
    0xacbf, // 5: ct_cal2
    0x0028, // 6: pll_cal1
    0x0028, // 7: pll_cal2
    0xff00, // 8: vco_auto
    0x8220, // 9: pll_ctrl
    0x0202, // 10: pll_bias
    0x4800, // 11: mix_cont
    0x1a94, // 12: p1_freq1
    0xd89d, // 13: p1_freq2
    0x8900, // 14: p1_freq3
    0x1e84, // 15: p2_freq1
    0x89d8, // 16: p2_freq2
    0x9d00, // 17: p2_freq3
    0x2a80, // 18: fn_ctrl
    0x0000, // 19: ext_mod
    0x0000, // 20: fmod
    0xa000, // 21: sdi_ctrl
    0x0207, // 22: gpo
    0x0000, // 23: t_vco
    0x0283, // 24: iqmod1
    0xf00f, // 25: iqmod2
    0x0000, // 26: iqmod3
    0x000f, // 27: iqmod4
    0x0000, // 28: t_ctrl
    0x1000, // 29: dev_ctrl
    0x0005, // 30: test
};

bool checked(uint8_t address, uint16_t value) noexcept {
    uint16_t actual = value;

    return rf_bus::mixer_transfer(false, address, actual) &&
           rf_bus::mixer_transfer(true, address, actual) && actual == value;
}

bool failed() noexcept {
    ready = false;
    rf_bus::mixer_hold_reset();
    return false;
}

}

void invalidate() noexcept {
    ready = false;
}

bool initialize() noexcept {
    ready = false;

    if (!rf_bus::mixer_reset())
        return failed();

    // GPO1 high in both banks: !ANT_BIAS off, including while ENBL=0.

    if (!checked(22, initial[22]))
        return failed();

    for (unsigned address = 0; address < 31; ++address) {
        uint16_t value = initial[address];

        if (!rf_bus::mixer_transfer(false, address, value))
            return failed();
    }

    constexpr uint8_t verify[] = { 0, 1, 11, 15, 16, 17, 21, 22 };

    for (const uint8_t address : verify) {
        uint16_t actual = 0;

        if (!rf_bus::mixer_transfer(true, address, actual) || actual != initial[address])
            return failed();
    }

    ready = true;
    return true;
}

bool configure(uint64_t lo_hz) noexcept {
    if (!ready || lo_hz < 84375000 || lo_hz > 5400000000ull)
        return false;

    // Pre-r6 Mayhem: choose the first divider that brings VCO to >=2.7 GHz.

    unsigned divider = 0;
    uint64_t vco = lo_hz;

    while (vco < 2700000000ull) {
        vco <<= 1;
        ++divider;
    }

    const unsigned prescaler = vco > 3200000000ull ? 2 : 1;
    const uint64_t n = (vco << (24 - prescaler)) / 40000000u;

    // Disable before changing PLL; re-enabling starts calibration.

    if (!checked(21, initial[21]) ||
        !checked(0, (initial[0] & ~7u) | (prescaler == 2 ? 3 : 2)) ||
        !checked(15, ((n >> 24) << 7) | (divider << 4) | (prescaler << 2)) ||
        !checked(16, (n >> 8) & 0xffff) || !checked(17, (n & 255) << 8) ||
        !checked(21, initial[21] | 0x4000))
        return failed();

    return true;
}

}
