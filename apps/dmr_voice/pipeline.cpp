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

// Behaviour ported from Mayhem proc_dmr_voice.cpp and dmr/voice_output.cpp,
// fd78b3b159f108d866931038dfdb2c6832ea447f. Storage and locking are PortaOS.
#include "pipeline.hpp"
#include "ambe_fec.h"
#include "vocoder/decoder.hpp"
#include "platform/lpc4320/interrupts.hpp"
#include <cstring>
#include <new>

extern "C" {
#include "phy/include/dmr/voice.h"
}

namespace portaos::dmr {

namespace {

constexpr unsigned SampleRate = 2457600;
alignas(Pipeline) uint8_t pipeline_storage[sizeof(Pipeline)];

}

Pipeline &fresh_pipeline() {
    return *new (pipeline_storage) Pipeline;
}

bool Pipeline::init(bool audio) {
    audio_enabled_ = audio;
    signalling_ = {};
    frontend_.reset();
    phy_ = portaos_dmr_init(phy_storage_, sizeof(phy_storage_), callback, this);

    if (!phy_)
        return false;

    configure();
    return true;
}

void Pipeline::set_audio_reset(void (*reset)() noexcept) {
    InterruptGuard guard;

    audio_reset_ = reset;
}

RxSignalling Pipeline::signalling() const {
    RxSignalling result = signalling_;
    const bool   recent = age_ < SampleRate / 2;

    result.source = call.source;
    result.destination = call.destination;
    result.color_code = recent ? color_code_ : -1;
    result.flags = selected_phase_ | (call.valid && recent ? 4u : 0u) |
                   (selected_phase_ && silence_samples_ < SampleRate / 2 ? RxCallActive : 0u);
    return result;
}

void Pipeline::clear_audio() {
    InterruptGuard guard;

    head_ = tail_ = count_ = 0;
    ++generation_;
    selected_phase_ = 0;

    // Like Mayhem reset_audio(): cancel PCM immediately on the RX owner,
    // without touching the foreground codec state or restarting audio DMA.

    if (audio_reset_)
        audio_reset_();
}

void Pipeline::reset_voice() {
    call.reset();
    silence_samples_ = SampleRate / 2;
    clear_audio();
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

    {
        InterruptGuard guard;

        generation = generation_;

        if (!count_) {
            std::memset(pcm, 0, sizeof(pcm));
            return false;
        }

        std::memcpy(channel, frames_[tail_], sizeof(channel));
        tail_ = (tail_ + 1) % 9;
        --count_;
    }

    if (!decoder_valid_ || decoder_generation_ != generation) {
        dmr_vocoder::reset();
        decoder_generation_ = generation;
        decoder_valid_ = true;
    }

    if (dmr_ambe_decode(channel, codec) >= 0) {
        dmr_vocoder::decode(codec, pcm);
    } else {
        // Mayhem emits one silent frame on bad FEC, preserving queued speech.
        std::memset(pcm, 0, sizeof(pcm));
        decoder_valid_ = false;
    }

    InterruptGuard guard;

    if (generation != generation_) {
        std::memset(pcm, 0, sizeof(pcm));
        return false;
    }

    ++decoded;
    return true;
}

void Pipeline::reset() {
    if (phy_)
        portaos_dmr_reset(phy_);

    reset_voice();
    age_ = SampleRate;
    color_code_ = -1;
    decoded = 0;
    overflow = false;
}

void Pipeline::configure() {
    reset();
    settling_ = SampleRate / 50;
}

void Pipeline::discontinuity() {
    reset();

    // Keep FIR histories, as in Mayhem; settling samples replace old history.
    if (settling_ < SampleRate / 500)
        settling_ = SampleRate / 500;
}

void Pipeline::advance(unsigned samples) {
    if (silence_samples_ < SampleRate / 2) {
        silence_samples_ += samples;

        if (silence_samples_ >= SampleRate / 2)
            reset_voice();
    }

    age_ = age_ < SampleRate ? age_ + samples : SampleRate;
}

void Pipeline::phy_sample(IQ16 iq) {
    portaos_dmr_sample(phy_, iq.i, iq.q);
}

void Pipeline::sample(IQ16 iq) {
    advance(Frontend::InputCount);

    if (settling_)
        settling_ = settling_ > Frontend::InputCount ? settling_ - Frontend::InputCount : 0;
    else
        phy_sample(iq);
}

IQ16 Pipeline::block(const IQ8 *input) {
    const IQ16 iq = frontend_.process(input);

    sample(iq);
    return iq;
}

void Pipeline::execute(const IQ8 *input) {
    IQ16 channel[16];

    for (unsigned i = 0; i < 16; ++i)
        channel[i] = frontend_.process(input + i * Frontend::InputCount);

    advance(2048);

    if (settling_) {
        settling_ = settling_ > 2048 ? settling_ - 2048 : 0;
        return;
    }

    for (const auto iq : channel)
        phy_sample(iq);
}

void Pipeline::callback(void *context, const dmr_burst_t *value) {
    static_cast<Pipeline *>(context)->burst(*value);
}

void Pipeline::burst(const dmr_burst_t &b) {
    ++signalling_.bursts;

    if (b.has_sync) {
        if (b.sync_kind == DMR_SYNC_BS_VOICE || b.sync_kind == DMR_SYNC_MS_VOICE)
            ++signalling_.voice_sync;
        else if (b.sync_kind == DMR_SYNC_BS_DATA || b.sync_kind == DMR_SYNC_MS_DATA)
            ++signalling_.data_sync;
    }

    const int cc = portaos_dmr_color_code(&b);

    if (cc >= 0)
        color_code_ = cc;

    age_ = 0;

    const bool voice_sync = b.has_sync && (b.sync_kind == DMR_SYNC_MS_VOICE || b.sync_kind == DMR_SYNC_BS_VOICE);

    if (b.has_sync && !voice_sync) {
        if (selected_phase_ && selected_phase_ != b.timeslot)
            return;

        reset_voice();
        call.header(b);

        if (call.valid) {
            selected_phase_ = b.timeslot;
            last_ = b.first_sample_index;
        }

        silence_samples_ = 0;
        return;
    }

    if (voice_sync && (!selected_phase_ || b.first_sample_index - last_ > 2304)) {
        if (selected_phase_)
            call.reset();

        clear_audio();
        selected_phase_ = b.timeslot;
        call.select(selected_phase_);
    }

    if (!selected_phase_ || selected_phase_ != b.timeslot)
        return;

    if (voice_sync)
        call.boundary();

    if (!b.has_sync) {
        dmr_emb_t emb;

        if (!dmr_emb_decode(&b, &emb)) {
            call.boundary();
            return;
        }

        if (emb.privacy) {
            reset_voice();
            return;
        }

        call.embedded(emb);
    }

    silence_samples_ = 0;
    last_ = b.first_sample_index;
    ++signalling_.accepted;

    if (!audio_enabled_)
        return;

    uint8_t payload[27];

    if (!dmr_voice_burst_extract(&b, payload))
        return;

    InterruptGuard guard;

    if (count_ <= 6) {
        for (unsigned i = 0; i < 3; ++i) {
            std::memcpy(frames_[head_], payload + i * 9, 9);
            head_ = (head_ + 1) % 9;
        }

        count_ += 3;
    } else
        overflow = true; // Diagnostic only: Mayhem drops the incoming burst.
}

}
