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

#include "live_rx.hpp"
#include "pipeline.hpp"
#include "platform/lpc4320/interrupts.hpp"

namespace portaos::dmr {

namespace {

alignas(4) uint32_t ring[4 * RxDmaBlockWords];
alignas(4) uint32_t snapshot[RxDmaBlockWords];

struct Receive {
    const DspContext *context;
    Pipeline         *pipeline;
    uint32_t          blocks = 0, missed = 0;
    volatile int32_t  error = 0;
    uint32_t          epoch = 0, configuration = 0;
    bool              gap_pending = false;
    unsigned          report_blocks = 0;
    RxSignalling      reported {};
};

void receive(void *cookie) noexcept {
    auto &rx = *static_cast<Receive *>(cookie);

    if (rx.error)
        return;

    // Mayhem RX thread: drain available snapshots, then yield until notified.
    // PendSV is the sole RX owner; DMA IRQ may preempt it.

    for (;;) {
        if (rx.context->stop_requested())
            return;

        const uint32_t configuration = rx.context->rx_configuration();

        if (configuration != rx.configuration) {
            rx.pipeline->configure();
            rx.configuration = configuration;
            rx.report_blocks = 0;

            const RxSignalling signalling = rx.pipeline->signalling();

            rx.reported = signalling;
            rx.context->publish_signalling(&signalling);
            rx.context->rx_configured(configuration);
        }

        RxDmaStatus   status {};
        const int32_t copied = rx.context->rx_copy(snapshot, &status);
        const bool    gap = status.missed != rx.missed;

        rx.gap_pending |= gap;
        rx.missed = status.missed;

        if (copied > 0) {
            if (rx.gap_pending) {
                rx.pipeline->discontinuity();
                rx.gap_pending = false;
            }

            rx.pipeline->execute(reinterpret_cast<const IQ8 *>(snapshot));
            ++rx.blocks;

            // Publish call edges/identity promptly, as Mayhem does for activity.
            // M0 decides which labels to redraw; counters alone never redraw.

            const RxSignalling signalling = rx.pipeline->signalling();
            const bool         changed = ((signalling.flags ^ rx.reported.flags) & (RxCallActive | 4u)) ||
                                 signalling.color_code != rx.reported.color_code ||
                                 signalling.source != rx.reported.source || signalling.destination != rx.reported.destination;

            if (++rx.report_blocks == 600 || changed) {
                rx.report_blocks = 0;
                rx.reported = signalling;
                rx.context->publish_signalling(&signalling);
            }
        }

        if (copied || gap)
            rx.context->publish(rx.blocks, rx.missed);

        if (copied < 0) {
            rx.error = copied;
            return;
        }

        if (!copied && !gap)
            break;
    }
}

int32_t service(void *cookie) noexcept {
    auto          &rx = *static_cast<Receive *>(cookie);
    InterruptGuard guard;

    if (rx.error)
        return -1;

    const uint32_t epoch = rx.pipeline->generation();

    if (rx.epoch != epoch) {
        rx.epoch = epoch;
        return AudioFlush;
    }

    return 0;
}

int32_t speech(void *cookie, int16_t *output, uint32_t capacity) noexcept {
    auto &rx = *static_cast<Receive *>(cookie);

    if (capacity != AudioPcmFrame)
        return -1;

    if (rx.context->stop_requested() || !rx.pipeline->queued())
        return 0;

    int16_t  pcm[160];
    uint32_t epoch;

    const bool valid = rx.pipeline->decode(pcm, epoch);

    // Resident calls service again before publishing: a changed generation
    // flushes both PCM and interpolation state, including in-flight decoding.

    if (!valid || epoch != rx.epoch || rx.pipeline->generation() != rx.epoch)
        return 0;

    for (unsigned i = 0; i < AudioPcmFrame; ++i) {
        int32_t value = int32_t(pcm[i]) * 4;

        if (value > 32767)
            value = 32767;

        if (value < -32768)
            value = -32768;

        output[i] = int16_t(value);
    }

    return AudioPcmFrame;
}

}

int32_t live_rx(const DspContext *context, int16_t *audio) noexcept {
    if (!context || !audio || !context->stop_requested || !context->publish ||
        !context->publish_signalling || !context->rx_start ||
        !context->rx_copy || !context->rx_stop || !context->audio_pcm_rx || !context->audio_pcm_reset || !context->rx_set_worker ||
        !context->rx_configuration || !context->rx_configured)
        return -31;

    if (context->stop_requested())
        return 0;

    auto &pipeline = fresh_pipeline();

    if (!pipeline.init())
        return -30;

    pipeline.set_audio_reset(context->audio_pcm_reset);

    Receive rx { context, &pipeline };

    if (!context->rx_set_worker(receive, &rx))
        return -32;

    int32_t result = context->rx_start(ring);

    if (!result) {
        rx.epoch = pipeline.generation();
        result = context->audio_pcm_rx(audio, speech, &rx, service);

        result = rx.error ? -40 + rx.error : result < 0 ? -50 + result
                                                        : 0;
    } else
        result -= 40;

    // Stop detaches the worker/cookie before this stack frame goes away,
    // even if DMA quiesce fails and resident ownership must be retained.

    if (context->rx_stop())
        return -60;

    return result;
}

}
