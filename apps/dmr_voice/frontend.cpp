/*
 * Copyright (C) 2014 Jared Boone, ShareBrained Technology, Inc.
 * Copyright (C) 2026 Belousov Oleg aka R1CBU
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

#include "frontend.hpp"
#include <cstring>

namespace portaos::dmr {

namespace {

constexpr int16_t First[] = { 1, 67, 165, 340, 599, 944, 1361, 1820, 2278, 2684, 2988, 3152, 3152, 2988, 2684, 2278, 1820, 1361, 944, 599, 340, 165, 67, 1 };

constexpr int16_t Second[] = { -26, -125, -180, -275, -342, -359, -286, -90, 250, 733, 1337, 2011, 2688, 3289, 3740, 3982, 3982, 3740, 3289, 2688, 2011, 1337, 733, 250, -90, -286, -359, -342, -275, -180, -125, -26 };

constexpr int16_t Channel[] = { -65, -202, -151, 217, 540, 131, -857, -1050, 504, 2253, 1206, -2807, -4874, 725, 13200, 23858, 23858, 13200, 725, -4874, -2807, 1206, 2253, 504, -1050, -857, 131, 540, 217, -151, -202, -65 };

int16_t saturate(int64_t value) {
    return value > 32767 ? 32767 : value < -32768 ? -32768
                                                  : int16_t(value);
}

template <size_t N>

IQ16 filter(const IQ16 (&samples)[N], const int16_t (&taps)[N], unsigned shift, bool round) {
    int64_t real = 0, imag = 0;

    for (size_t j = 0; j < N; j += 2) {
#if defined(__ARM_FEATURE_DSP)
        const uint32_t t = uint16_t(taps[j]) | (uint32_t(uint16_t(taps[j + 1])) << 16);
        const uint32_t i = uint16_t(samples[j].i) | (uint32_t(uint16_t(samples[j + 1].i)) << 16);
        const uint32_t q = uint16_t(samples[j].q) | (uint32_t(uint16_t(samples[j + 1].q)) << 16);

        asm("smlald %Q0, %R0, %1, %2" : "+r"(real) : "r"(i), "r"(t));
        asm("smlald %Q0, %R0, %1, %2" : "+r"(imag) : "r"(q), "r"(t));
#else
        real += int64_t(samples[j].i) * taps[j] + int64_t(samples[j + 1].i) * taps[j + 1];
        imag += int64_t(samples[j].q) * taps[j] + int64_t(samples[j + 1].q) * taps[j + 1];
#endif
    }

    const int64_t bias = round ? int64_t(1) << (shift - 1) : 0;

    return { saturate((real + bias) >> shift), saturate((imag + bias) >> shift) };
}

}

void Frontend::reset() {
    *this = {};
}

IQ16 Frontend::process(const IQ8 *block) {
    for (unsigned half = 0; half < 2; ++half) {
        std::memmove(second_, second_ + 8, 24 * sizeof(IQ16));

        for (unsigned group = 0; group < 8; ++group) {
            std::memmove(first_, first_ + 8, 16 * sizeof(IQ16));

            for (unsigned j = 0; j < 8; ++j) {
                const IQ8     value = *block++;
                const int16_t i = value.i, q = value.q;

                // e^(-j*pi*n/2); every block starts at phase zero.

                first_[16 + j] = j % 4 == 0 ? IQ16 { i, q } : j % 4 == 1 ? IQ16 { q, int16_t(-i) }
                                                          : j % 4 == 2   ? IQ16 { int16_t(-i), int16_t(-q) }
                                                                         : IQ16 { int16_t(-q), i };
            }

            second_[24 + group] = filter(first_, First, 7, true);
        }

        std::memmove(channel_, channel_ + 1, 31 * sizeof(IQ16));
        channel_[31] = filter(second_, Second, 15, true);
    }

    return filter(channel_, Channel, 16, false);
}

}
