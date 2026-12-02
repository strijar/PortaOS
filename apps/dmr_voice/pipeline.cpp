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
#include "platform/lpc4320/interrupts.hpp"
#include <cstring>

extern "C" {
#include "phy/include/dmr/voice.h"
}

namespace portaos::dmr {

bool Pipeline::init(bool audio) {
    audio_enabled_ = audio;
    signalling_ = {};
    phy_ = portaos_dmr_init(phy_storage_, sizeof(phy_storage_), callback, this);

    if (!phy_)
        return false;

    reset();
    return true;
}

RxSignalling Pipeline::signalling() const {
    RxSignalling result = signalling_;

    result.source = call.source;
    result.destination = call.destination;
    result.color_code = call.color_code;
    result.flags = call.phase | (call.valid ? 4u : 0u) | (call.privacy ? 8u : 0u);

    return result;
}

void Pipeline::clear_audio() {
    InterruptGuard guard;

    // RX never touches decoder state or the consumer's in-flight PCM.
    head_ = tail_ = count_ = 0;
    ++generation_;
}

unsigned Pipeline::queued() const {
    InterruptGuard guard;

    return count_;
}

uint32_t Pipeline::generation() const {
    InterruptGuard guard;

    return generation_;
}

bool Pipeline::decode(int16_t (&pcm)[160], uint32_t &generation) {
    uint8_t channel[9], codec[7];
    bool    available;

    {
        InterruptGuard guard;

        generation = generation_;
        available = count_ != 0;

        if (available) {
            std::memcpy(channel, frames_[tail_], sizeof(channel));
            tail_ = (tail_ + 1) % 9;
            --count_;
        }
    }

    if (!available) {
        std::memset(pcm, 0, sizeof(pcm));
        return false;
    }

    // Only bounded queue copies/publication mask IRQs. FEC/reset/decode run
    // with the caller's original mask, allowing the RX producer to preempt.
    if (!decoder_valid_ || decoder_generation_ != generation) {
        dmr_vocoder::reset();
        decoder_generation_ = generation;
        decoder_valid_ = true;
    }

    if (dmr_ambe_decode(channel, codec) < 0) {
        {
            InterruptGuard guard;

            // An error in the old channel must not clear a newly queued one.
            if (generation == generation_)
                clear_audio();
        }

        std::memset(pcm, 0, sizeof(pcm));
        return false;
    }

    dmr_vocoder::decode(codec, pcm);

    {
        InterruptGuard guard;

        available = generation == generation_;

        if (available)
            ++decoded;
    }

    if (!available)
        std::memset(pcm, 0, sizeof(pcm));

    return available;
}

void Pipeline::reset() {
    frontend_.reset();
    call.reset();

    if (phy_)
        portaos_dmr_reset(phy_);

    clear_audio();

    {
        InterruptGuard guard;

        decoded = 0;
        overflow = false;
    }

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
    ++signalling_.bursts;

    if (value.has_sync) {
        if (value.sync_kind == DMR_SYNC_BS_VOICE || value.sync_kind == DMR_SYNC_MS_VOICE)
            ++signalling_.voice_sync;
        else if (value.sync_kind == DMR_SYNC_BS_DATA || value.sync_kind == DMR_SYNC_MS_DATA)
            ++signalling_.data_sync;
    }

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

    ++signalling_.accepted;

    if (!audio_enabled_)
        return;

    uint8_t channel[27];

    if (!dmr_voice_burst_extract(&value, channel)) {
        clear_audio();
        return;
    }

    InterruptGuard guard;

    // Mayhem queues nine channel frames. Publish whole bursts atomically;
    // overflow invalidates pending/decoding audio instead of overwriting it.
    if (count_ > 6) {
        clear_audio();
        overflow = true;
        return;
    }

    for (unsigned frame = 0; frame < 3; ++frame) {
        std::memcpy(frames_[head_], channel + frame * 9, 9);
        head_ = (head_ + 1) % 9;
    }

    count_ += 3;
}

}
