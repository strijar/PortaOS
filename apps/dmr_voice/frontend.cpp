/*
 * Copyright (C) 2014 Jared Boone, ShareBrained Technology, Inc.
 * Copyright (C) 2026 Belousov Oleg aka R1CBU
 *
 * This file is part of PortaOS.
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
#include <array>

// Kernels adapted from Mayhem fd78b3b159f108d866931038dfdb2c6832ea447f
// firmware/baseband/dsp_decimate.cpp: the two Decim8 kernels and
// FIRAndDecimateComplex. Fixed storage/API; no ChibiOS, heap or CMSIS dependency.

namespace portaos::dmr {

namespace {

constexpr int16_t First[] = { 1, 67, 165, 340, 599, 944, 1361, 1820, 2278, 2684, 2988, 3152, 3152, 2988, 2684, 2278, 1820, 1361, 944, 599, 340, 165, 67, 1 };

constexpr int16_t Second[] = { -26, -125, -180, -275, -342, -359, -286, -90, 250, 733, 1337, 2011, 2688, 3289, 3740, 3982, 3982, 3740, 3289, 2688, 2011, 1337, 733, 250, -90, -286, -359, -342, -275, -180, -125, -26 };

constexpr int16_t Channel[] = { -65, -202, -151, 217, 540, 131, -857, -1050, 504, 2253, 1206, -2807, -4874, 725, 13200, 23858, 23858, 13200, 725, -4874, -2807, 1206, 2253, 504, -1050, -857, 131, 540, 217, -151, -202, -65 };

// Portable definitions model the same packed instructions for host verification.

constexpr uint32_t pack(int16_t lo, int16_t hi) {
    return uint16_t(lo) | (uint32_t(uint16_t(hi)) << 16);
}

struct Accum {
    int32_t i = 0, q = 0;

    int32_t real() const {
        return i;
    }

    int32_t imag() const {
        return q;
    }
};

inline uint32_t rev16(uint32_t x) {
#if defined(__ARM_FEATURE_DSP)
    asm("rev16 %0, %1" : "=r"(x) : "r"(x));
    return x;
#else
    return ((x & 0x00ff00ffu) << 8) | ((x >> 8) & 0x00ff00ffu);
#endif
}

inline uint32_t pkhbt(uint32_t a, uint32_t b, unsigned shift = 0) {
#if defined(__ARM_FEATURE_DSP)
    uint32_t result;

    asm("pkhbt %0, %1, %2, lsl %3" : "=r"(result) : "r"(a), "r"(b), "I"(shift));
    return result;
#else
    return (a & 0xffffu) | ((b << shift) & 0xffff0000u);
#endif
}

inline uint32_t pkhtb(uint32_t a, uint32_t b, unsigned shift) {
#if defined(__ARM_FEATURE_DSP)
    uint32_t result;

    asm("pkhtb %0, %1, %2, asr %3" : "=r"(result) : "r"(a), "r"(b), "I"(shift));
    return result;
#else
    return (a & 0xffff0000u) | ((b >> shift) & 0xffffu);
#endif
}

inline uint32_t sxtb16(uint32_t x, unsigned rotate = 0) {
#if defined(__ARM_FEATURE_DSP)
    if (rotate)
        asm("sxtb16 %0, %1, ror #8" : "=r"(x) : "r"(x));
    else
        asm("sxtb16 %0, %1" : "=r"(x) : "r"(x));
    return x;
#else
    x >>= rotate;
    return pack(int8_t(x), int8_t(x >> 16));
#endif
}

inline int32_t smlad(uint32_t a, uint32_t b, int32_t sum) {
#if defined(__ARM_FEATURE_DSP)
    asm("smlad %0, %1, %2, %0" : "+r"(sum) : "r"(a), "r"(b));
    return sum;
#else
    return int32_t(uint32_t(sum) + uint32_t(int32_t(int16_t(a)) * int16_t(b)) + uint32_t(int32_t(int16_t(a >> 16)) * int16_t(b >> 16)));
#endif
}

inline int32_t smlsd(uint32_t a, uint32_t b, int32_t sum) {
#if defined(__ARM_FEATURE_DSP)
    asm("smlsd %0, %1, %2, %0" : "+r"(sum) : "r"(a), "r"(b));
    return sum;
#else
    return int32_t(uint32_t(sum) + uint32_t(int32_t(int16_t(a)) * int16_t(b)) - uint32_t(int32_t(int16_t(a >> 16)) * int16_t(b >> 16)));
#endif
}

inline int32_t round_high(int32_t a, int32_t b) {
#if defined(__ARM_FEATURE_DSP)
    int32_t result;

    asm("smmulr %0, %1, %2" : "=r"(result) : "r"(a), "r"(b));
    return result;
#else
    return (int64_t(a) * b + (int64_t(1) << 31)) >> 32;
#endif
}

inline int16_t saturate(int32_t x) {
#if defined(__ARM_FEATURE_DSP)
    asm("ssat %0, #16, %1" : "=r"(x) : "r"(x));
    return int16_t(x);
#else
    return x > 32767 ? 32767 : x < -32768 ? -32768
                                          : int16_t(x);
#endif
}

template <size_t N, bool Fs4>

constexpr auto packed_taps(const int16_t (&taps)[N]) {
    std::array<uint32_t, N / 2> result {};

    for (size_t j = 0; j < N; j += 2)
        result[j / 2] = pack(Fs4 && (j & 3) == 2 ? -taps[j] : taps[j], taps[j + 1]);

    return result;
}

constexpr auto      first_taps = packed_taps<24, true>(First);
constexpr auto      second_taps = packed_taps<32, false>(Second);

static inline Accum mac_fs4_shift(
    const uint32_t *const z,
    const uint32_t *const t,
    const size_t          index,
    const Accum           accum
) {
    /* Accumulate sample * tap results for samples already in z buffer.
     * Multiply using swap/negation to achieve Fs/4 shift.
     * For iterations where samples are shifting out of z buffer (being discarded).
     * Expect negated tap t[2] to accomodate instruction set limitations.
     */

    const bool negated_t2 = index & 1;
    const auto q1_i0 = z[index * 2 + 0];
    const auto i1_q0 = z[index * 2 + 1];
    const auto t1_t0 = t[index];
    const auto real = negated_t2 ? smlsd(q1_i0, t1_t0, accum.real()) : smlad(q1_i0, t1_t0, accum.real());
    const auto imag = negated_t2 ? smlad(i1_q0, t1_t0, accum.imag()) : smlsd(i1_q0, t1_t0, accum.imag());

    return { real, imag };
}

static inline Accum mac_shift(
    const uint32_t *const z,
    const uint32_t *const t,
    const size_t          index,
    const Accum           accum
) {
    /* Accumulate sample * tap results for samples already in z buffer.
     * For iterations where samples are shifting out of z buffer (being discarded).
     * real += i1 * t1 + i0 * t0
     * imag += q1 * t1 + q0 * t0
     */
    const auto i1_i0 = z[index * 2 + 0];
    const auto q1_q0 = z[index * 2 + 1];
    const auto t1_t0 = t[index];
    const auto real = smlad(i1_i0, t1_t0, accum.real());
    const auto imag = smlad(q1_q0, t1_t0, accum.imag());

    return { real, imag };
}

static inline Accum mac_fs4_shift_and_store(
    uint32_t *const       z,
    const uint32_t *const t,
    const size_t          decimation_factor,
    const size_t          index,
    const Accum           accum
) {
    /* Accumulate sample * tap results for samples already in z buffer.
     * Place new samples into z buffer.
     * Expect negated tap t[2] to accomodate instruction set limitations.
     */

    const bool negated_t2 = index & 1;
    const auto q1_i0 = z[decimation_factor + index * 2 + 0];
    const auto i1_q0 = z[decimation_factor + index * 2 + 1];
    const auto t1_t0 = t[decimation_factor / 2 + index];

    z[index * 2 + 0] = q1_i0;

    const auto real = negated_t2 ? smlsd(q1_i0, t1_t0, accum.real()) : smlad(q1_i0, t1_t0, accum.real());

    z[index * 2 + 1] = i1_q0;

    const auto imag = negated_t2 ? smlad(i1_q0, t1_t0, accum.imag()) : smlsd(i1_q0, t1_t0, accum.imag());

    return { real, imag };
}

static inline Accum mac_shift_and_store(
    uint32_t *const       z,
    const uint32_t *const t,
    const size_t          decimation_factor,
    const size_t          index,
    const Accum           accum
) {
    /* Accumulate sample * tap results for samples already in z buffer.
     * Place new samples into z buffer.
     * Expect negated tap t[2] to accomodate instruction set limitations.
     */
    const auto i1_i0 = z[decimation_factor + index * 2 + 0];
    const auto q1_q0 = z[decimation_factor + index * 2 + 1];
    const auto t1_t0 = t[decimation_factor / 2 + index];

    z[index * 2 + 0] = i1_i0;

    const auto real = smlad(i1_i0, t1_t0, accum.real());

    z[index * 2 + 1] = q1_q0;

    const auto imag = smlad(q1_q0, t1_t0, accum.imag());

    return { real, imag };
}

static inline Accum mac_fs4_shift_and_store_new_c8_samples(
    uint32_t *const       z,
    const uint32_t *const t,
    const uint32_t *const in,
    const size_t          decimation_factor,
    const size_t          index,
    const size_t          length,
    const Accum           accum
) {
    /* Accumulate sample * tap results for new samples.
     * Place new samples into z buffer.
     * Expect negated tap t[2] to accomodate instruction set limitations.
     */

    const bool negated_t2 = index & 1;
    const auto q1_i1_q0_i0 = in[index];
    const auto t1_t0 = t[(length - decimation_factor) / 2 + index];
    const auto i1_q1_i0_q0 = rev16(q1_i1_q0_i0);
    const auto i1_q1_q0_i0 = pkhbt(q1_i1_q0_i0, i1_q1_i0_q0);
    const auto q1_i0 = sxtb16(i1_q1_q0_i0);
    const auto i1_q0 = sxtb16(i1_q1_q0_i0, 8);

    z[length - decimation_factor * 2 + index * 2 + 0] = q1_i0;

    const auto real = negated_t2 ? smlsd(q1_i0, t1_t0, accum.real()) : smlad(q1_i0, t1_t0, accum.real());

    z[length - decimation_factor * 2 + index * 2 + 1] = i1_q0;

    const auto imag = negated_t2 ? smlad(i1_q0, t1_t0, accum.imag()) : smlsd(i1_q0, t1_t0, accum.imag());

    return { real, imag };
}

static inline Accum mac_shift_and_store_new_c16_samples(
    uint32_t *const       z,
    const uint32_t *const t,
    const uint32_t *const in,
    const size_t          decimation_factor,
    const size_t          index,
    const size_t          length,
    const Accum           accum
) {
    /* Accumulate sample * tap results for new samples.
     * Place new samples into z buffer.
     * Expect negated tap t[2] to accomodate instruction set limitations.
     */

    const auto q0_i0 = in[index * 2 + 0];
    const auto q1_i1 = in[index * 2 + 1];
    const auto i1_i0 = pkhbt(q0_i0, q1_i1, 16);
    const auto q1_q0 = pkhtb(q1_i1, q0_i0, 16);
    const auto t1_t0 = t[(length - decimation_factor) / 2 + index];

    z[length - decimation_factor * 2 + index * 2 + 0] = i1_i0;

    const auto real = smlad(i1_i0, t1_t0, accum.real());

    z[length - decimation_factor * 2 + index * 2 + 1] = q1_q0;

    const auto imag = smlad(q1_q0, t1_t0, accum.imag());

    return { real, imag };
}

static inline uint32_t scale_round_and_pack(
    const Accum   value,
    const int32_t scale_factor
) {
    /* Multiply 32-bit components of the complex<int32_t> by a scale factor,
     * into int64_ts, then round to nearest LSB (1 << 32), saturate to 16 bits,
     * and pack into a complex<int16_t>.
     */
    const auto scaled_real = round_high(value.real(), scale_factor);
    const auto saturated_real = saturate(scaled_real);

    const auto scaled_imag = round_high(value.imag(), scale_factor);
    const auto saturated_imag = saturate(scaled_imag);

    return pack(saturated_real, saturated_imag);
}

uint32_t first8(uint32_t *z, const IQ8 *input) {
    uint32_t in[4];

    std::memcpy(in, input, sizeof(in));

    const uint32_t *t = first_taps.data();
    Accum           accum;

    // Oldest samples are discarded.
    accum = mac_fs4_shift(z, t, 0, accum);
    accum = mac_fs4_shift(z, t, 1, accum);
    accum = mac_fs4_shift(z, t, 2, accum);
    accum = mac_fs4_shift(z, t, 3, accum);

    // Middle samples are shifted earlier in the "z" delay buffer.
    accum = mac_fs4_shift_and_store(z, t, 8, 0, accum);
    accum = mac_fs4_shift_and_store(z, t, 8, 1, accum);
    accum = mac_fs4_shift_and_store(z, t, 8, 2, accum);
    accum = mac_fs4_shift_and_store(z, t, 8, 3, accum);

    // Newest samples come from "in" buffer, are copied to "z" delay buffer.
    accum = mac_fs4_shift_and_store_new_c8_samples(z, t, in, 8, 0, 24, accum);
    accum = mac_fs4_shift_and_store_new_c8_samples(z, t, in, 8, 1, 24, accum);
    accum = mac_fs4_shift_and_store_new_c8_samples(z, t, in, 8, 2, 24, accum);
    accum = mac_fs4_shift_and_store_new_c8_samples(z, t, in, 8, 3, 24, accum);

    return scale_round_and_pack(accum, 0x2000000);
}

uint32_t second8(uint32_t *z, const uint32_t *in) {
    const uint32_t *t = second_taps.data();
    Accum           accum;

    // Oldest samples are discarded.

    accum = mac_shift(z, t, 0, accum);
    accum = mac_shift(z, t, 1, accum);
    accum = mac_shift(z, t, 2, accum);
    accum = mac_shift(z, t, 3, accum);

    // Middle samples are shifted earlier in the "z" delay buffer.

    accum = mac_shift_and_store(z, t, 8, 0, accum);
    accum = mac_shift_and_store(z, t, 8, 1, accum);
    accum = mac_shift_and_store(z, t, 8, 2, accum);
    accum = mac_shift_and_store(z, t, 8, 3, accum);
    accum = mac_shift_and_store(z, t, 8, 4, accum);
    accum = mac_shift_and_store(z, t, 8, 5, accum);
    accum = mac_shift_and_store(z, t, 8, 6, accum);
    accum = mac_shift_and_store(z, t, 8, 7, accum);

    // Newest samples come from "in" buffer, are copied to "z" delay buffer.

    accum = mac_shift_and_store_new_c16_samples(z, t, in, 8, 0, 32, accum);
    accum = mac_shift_and_store_new_c16_samples(z, t, in, 8, 1, 32, accum);
    accum = mac_shift_and_store_new_c16_samples(z, t, in, 8, 2, 32, accum);
    accum = mac_shift_and_store_new_c16_samples(z, t, in, 8, 3, 32, accum);

    return scale_round_and_pack(accum, 0x20000);
}

inline void channel_mac(uint32_t sample, uint32_t tap, int64_t &real, int64_t &imag) {
#if defined(__ARM_FEATURE_DSP)
    asm("smlsld %Q0, %R0, %1, %2" : "+r"(real) : "r"(sample), "r"(tap));
    asm("smlaldx %Q0, %R0, %1, %2" : "+r"(imag) : "r"(sample), "r"(tap));
#else
    real += int64_t(int16_t(sample)) * int16_t(tap);
    imag += int64_t(int16_t(sample >> 16)) * int16_t(tap);
#endif
}

}

void Frontend::reset() {
    *this = {};
}

IQ16 Frontend::process(const IQ8 *block) {
    for (unsigned half = 0; half < 2; ++half) {
        uint32_t decimated[8];

        for (unsigned group = 0; group < 8; ++group)
            decimated[group] = first8(first_, block + half * 64 + group * 8);

        const uint32_t sample = second8(second_, decimated);

        channel_[head_] = channel_[head_ + 32] = sample;
        head_ = (head_ + 1) & 31;
    }

    const uint32_t *z = channel_ + head_;
    int64_t         real = 0, imag = 0;

    // Mayhem's real channel taps are symmetric: reversed taps equal Channel.
    // Same mirrored window and eight-MAC unrolling as FIRAndDecimateComplex.

    for (unsigned j = 0; j < 32; j += 8) {
        channel_mac(z[j + 0], uint16_t(Channel[j + 0]), real, imag);
        channel_mac(z[j + 1], uint16_t(Channel[j + 1]), real, imag);
        channel_mac(z[j + 2], uint16_t(Channel[j + 2]), real, imag);
        channel_mac(z[j + 3], uint16_t(Channel[j + 3]), real, imag);
        channel_mac(z[j + 4], uint16_t(Channel[j + 4]), real, imag);
        channel_mac(z[j + 5], uint16_t(Channel[j + 5]), real, imag);
        channel_mac(z[j + 6], uint16_t(Channel[j + 6]), real, imag);
        channel_mac(z[j + 7], uint16_t(Channel[j + 7]), real, imag);
    }

    return { saturate(int32_t(real >> 16)), saturate(int32_t(imag >> 16)) };
}

}
