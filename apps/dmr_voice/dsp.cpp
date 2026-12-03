/*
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

#include "system/dsp_abi.hpp"
#include "live_rx.hpp"

namespace {

alignas(4) int16_t audio_samples[portaos::AudioPcmSamples];

}

extern "C" int32_t dsp_entry(const portaos::DspContext *context) {
    if (!context || context->abi != 2 || context->size != sizeof(*context) ||
        context->mode != 1 || !context->stop_requested ||
        ((*reinterpret_cast<volatile uint32_t *>(0xe000ed00) >> 4) & 0xfff) != 0xc24)
        return -1;

    if (context->stop_requested())
        return 0;

    return portaos::dmr::live_rx(context, audio_samples);
}
