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

#pragma once

#include "frontend.hpp"
#include "call_info.hpp"
#include "receiver.h"
#include "system/dsp_abi.hpp"

namespace portaos::dmr {

// One M4 RX producer calls sample/block/burst/reset; one foreground consumer
// calls decode. RX may preempt decode, but must not reenter itself. init/reset
// from foreground require RX quiescence. Only one Pipeline may use the vocoder.

class Pipeline {
  public:
    bool         init(bool audio = true);
    RxSignalling signalling() const;
    void         reset();
    void         discontinuity();
    void         configure();               // Retune: reset PHY/voice, keep FIR, settle 20 ms.
    void         execute(const IQ8 *block); // 2048 IQ8 samples, one DMA snapshot.
    void         set_audio_reset(void (*reset)() noexcept);
    void         sample(IQ16 iq);
    IQ16         block(const IQ8 *input);
    void         burst(const dmr_burst_t &value);
    bool         decode(int16_t (&pcm)[160], uint32_t &generation);
    unsigned     queued() const;
    uint32_t     generation() const;

    // decode returns one frame, never calls GUI/audio, and leaves IRQ masking
    // as it was on entry. False gives zero PCM. A returned generation must be
    // checked before publishing PCM; a later generation change requires flush.

    CallInfo call;
    bool     overflow = false;
    unsigned decoded = 0;

  private:
    void        clear_audio();
    void        reset_voice();
    void        advance(unsigned samples); // Raw IQ at 2457600 Hz.
    void        phy_sample(IQ16 iq);
    static void callback(void *context, const dmr_burst_t *value);

    alignas(8) uint8_t phy_storage_[3608] {};
    dmr_phy_rx  *phy_ = nullptr;
    Frontend     frontend_;
    uint64_t     last_ = 0;
    unsigned     selected_phase_ = 0;
    unsigned     silence_samples_ = 2457600 / 2;
    unsigned     age_ = 2457600;
    unsigned     settling_ = 0;
    int          color_code_ = -1;
    void         (*audio_reset_)() noexcept = nullptr;
    uint8_t      frames_[9][9] {};
    unsigned     head_ = 0, tail_ = 0, count_ = 0;
    uint32_t     generation_ = 0, decoder_generation_ = 0;
    bool         decoder_valid_ = false;
    bool         audio_enabled_ = true;
    RxSignalling signalling_ {};
};

// Reconstruct the one shared instance only while RX/decoder are quiescent.

Pipeline &fresh_pipeline();

}
