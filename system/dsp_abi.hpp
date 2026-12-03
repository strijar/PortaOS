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

#include <cstdint>

namespace portaos {

constexpr uint32_t AudioBlockWords = 240;                  // 10 ms at 24 kHz.
constexpr uint32_t AudioStrideWords = AudioBlockWords + 4; // Gap distinguishes a completed source from the next slot.
constexpr uint32_t AudioBufferWords = 3 * AudioStrideWords;

// Optional bounded work between DMA polls: 0=continue. AudioFlush quiesces
// legacy stereo streams; mono RX clears PCM in place and keeps DMA running.
// Any other value is a service error. Never write published DMA buffers here.

constexpr int32_t            AudioFlush = 2;
using AudioService = int32_t (*)(void *) noexcept;
using AudioFill = int32_t    (*)(void *, uint32_t *, uint32_t) noexcept; // capacity words, 0=end, negative=error

constexpr uint32_t AudioPcmSamples = 640; // 80 ms mono PCM16 at 8 kHz.
constexpr uint32_t AudioPcmFrame = 160;   // One AMBE frame, 20 ms.

// Live RX only: 160=frame, 0=no frame yet, negative=error. Never signals EOS.

using AudioPcmFill = int32_t (*)(void *, int16_t *, uint32_t) noexcept;

using RxWorker = void (*)(void *) noexcept;

constexpr uint32_t RxDmaBlockWords = 1024; // 2048 IQ8 pairs, four blocks per ring.

constexpr uint32_t RxCallActive = 1u << 4; // Selected call, cleared by terminator/reset/0.5 s timeout.

// Cumulative detections since Start; call fields describe the current selection.

struct RxSignalling {
    uint32_t bursts = 0, voice_sync = 0, data_sync = 0, accepted = 0;
    uint32_t source = 0, destination = 0;
    int32_t  color_code = -1;
    uint32_t flags = 0; // Relative phase bits 0..1, valid IDs bit 2, privacy bit 3, call active bit 4.
};

struct RxDmaStatus {
    uint32_t completed, missed;
    int32_t  error;
};

// No GUI pointers cross cores. M4 callbacks live in resident Flash and are
// borrowed only for the duration of entry. Stop is cooperative, generation-bound.

struct DspContext {
    uint32_t abi, size, generation;
    bool     (*stop_requested)();
    void     (*publish)(uint32_t frames, uint32_t checksum);
    int32_t  (*audio_play)(const uint32_t *samples, uint32_t count);
    int32_t  (*audio_stream)(uint32_t *buffers, AudioFill fill, void *cookie, AudioService service);

    // Fixed pre-r6 2.4576 MHz RX: SGPIO + DMA. Caller prepares RF/sample
    // clock and compatible CPLD first; no RF/CPLD programming here.
    // Start: 0=armed. Copy: 1=valid block, 0=none/discarded, negative=error.
    // Stop: 0=quiescent, negative=retain ring/ownership. One serialized caller;
    // snapshot/status must not overlap ring or each other. Discard snapshot
    // unless copy returned 1. Stop halts/disables DMA before stopping SGPIO capture.

    int32_t (*rx_start)(uint32_t *ring) = nullptr;
    int32_t (*rx_copy)(uint32_t *snapshot, RxDmaStatus *status) = nullptr;
    int32_t (*rx_stop)() = nullptr;

    // Optional RX-only deferred consumer; register before Start from Thread.
    // PendSV may preempt foreground; DMA IRQ may preempt it. No speech decode,
    // GUI, blocking, Start/Stop or registration from this callback. It alone
    // owns rx_copy while attached. Start failure/Stop removes it and pending IRQ.

    bool     (*rx_set_worker)(RxWorker worker, void *cookie) = nullptr;
    uint32_t mode = 0; // Application mode; DMR accepts 1=voice RX.
    void     (*publish_signalling)(const RxSignalling *) = nullptr;
    int32_t  (*audio_pcm_rx)(int16_t *samples, AudioPcmFill fill, void *cookie, AudioService service) = nullptr;

    // RX owner cancels PCM/interpolation without stopping DMA, like Mayhem.

    void (*audio_pcm_reset)() noexcept = nullptr;

    // M0 retune sequence; RX owner ACKs after resetting PHY/PCM and signalling.

    uint32_t (*rx_configuration)() noexcept = nullptr;
    void     (*rx_configured)(uint32_t sequence) noexcept = nullptr;
};

// Terminal M4 failure: audio[] is a fatal snapshot; running stays set.
// This never acknowledges DMA stop or permits application RAM reuse.

constexpr int32_t DspFatal = -1000;

struct DspStatus {
    uint32_t generation, running, frames, checksum;
    int32_t  result;

    // Audio snapshot after park; RX DMA error: control/destination/LLI/config.
    // Fatal snapshot when result == DspFatal, with running still set.

    uint32_t audio[4] {};

    // Live RX diagnostics, cumulative until next Start; not an atomic tuple.

    uint32_t     rx_metrics[4] {}; // Max copy+DSP us/block, max copy us, backlog drops, unsafe copies.
    RxSignalling signalling {};
    uint32_t     audio_metrics[4] {}; // RX: TC IRQs, published 20 ms PCM frames, PCM underrun events, max IRQ gap us.
};

}
