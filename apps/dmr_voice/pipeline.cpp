/*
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

#include "pipeline.hpp"
#include "ambe_fec.h"
#include "vocoder/decoder.hpp"
#include <cstring>

extern "C" {
#include "phy/include/dmr/voice.h"
}

namespace portaos::dmr {

bool Pipeline::init() {
    phy_ = portaos_dmr_init(phy_storage_, sizeof(phy_storage_), callback, this);

    if (!phy_)
        return false;

    reset();
    return true;
}

void Pipeline::clear_audio() {
    std::memset(pcm, 0, sizeof(pcm));
    ready = false;
    dmr_vocoder::reset();
}

void Pipeline::consume() {
    ready = false;
}

void Pipeline::reset() {
    frontend_.reset();
    call.reset();

    if (phy_)
        portaos_dmr_reset(phy_);

    clear_audio();
    decoded = 0;
    overflow = false;
    have_last_ = false;
    last_ = 0;
}

void Pipeline::sample(IQ16 iq) {
    const unsigned phase = call.phase;

    call.advance(1);

    if (phase && !call.phase) {
        clear_audio();
        have_last_ = false;
    }

    portaos_dmr_sample(phy_, iq.i, iq.q);
}

IQ16 Pipeline::block(const IQ8 *input) {
    const IQ16 iq = frontend_.process(input);

    sample(iq);
    return iq;
}

void Pipeline::callback(void *context, const dmr_burst_t *value) {
    static_cast<Pipeline *>(context)->burst(*value);
}

void Pipeline::burst(const dmr_burst_t &value) {
    if (value.timeslot < 1 || value.timeslot > 2 || (call.phase && call.phase != value.timeslot))
        return;

    if (have_last_ && value.first_sample_index <= last_)
        return;

    const int  old_cc = call.color_code;
    const bool gap = have_last_ && value.first_sample_index - last_ > 1728;
    const bool voice = call.process(value);

    last_ = value.first_sample_index;
    have_last_ = true;

    if (!voice || gap || (old_cc >= 0 && call.color_code != old_cc))
        clear_audio();

    if (!voice)
        return;

    // Never replay/overwrite an unread burst with decoder history from it.

    if (ready) {
        clear_audio();
        overflow = true;
        return;
    }

    uint8_t channel[27], codec[3][7];

    if (!dmr_voice_burst_extract(&value, channel)) {
        clear_audio();
        return;
    }

    for (unsigned frame = 0; frame < 3; ++frame) {
        if (dmr_ambe_decode(channel + frame * 9, codec[frame]) < 0) {
            clear_audio();
            return;
        }
    }

    for (unsigned frame = 0; frame < 3; ++frame)
        dmr_vocoder::decode(codec[frame], pcm + frame * 160);

    decoded += 3;
    ready = true;
}

}
