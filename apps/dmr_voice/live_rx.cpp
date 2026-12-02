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
    uint32_t          epoch = 0;
    int16_t           pcm[160] {};
    unsigned          position = 160;
    int32_t           previous = 0;
    bool              playing = false;
    volatile bool     decoding = false;
};

void receive(void *cookie) noexcept {
    auto &rx = *static_cast<Receive *>(cookie);

    if (rx.error)
        return;

    // RX owns PHY and the snapshot; DMA IRQ can preempt this worker.
    for (unsigned block = 0; block < 3; ++block) {
        if (rx.context->stop_requested())
            return;

        RxDmaStatus   status {};
        const int32_t copied = rx.context->rx_copy(snapshot, &status);
        const bool    gap = status.missed != rx.missed;

        if (gap || copied < 0)
            rx.pipeline->reset();

        rx.missed = status.missed;

        if (copied > 0) {
            const auto *iq = reinterpret_cast<const IQ8 *>(snapshot);

            for (unsigned offset = 0; offset < sizeof(snapshot) / sizeof(IQ8); offset += Frontend::InputCount)
                rx.pipeline->block(iq + offset);

            ++rx.blocks;
        }

        if (copied || gap) {
            const RxSignalling signalling = rx.pipeline->signalling();

            rx.context->publish_signalling(&signalling);
            rx.context->publish(rx.blocks, rx.missed);
        }

        if (copied < 0) {
            rx.error = copied;
            return;
        }

        if (!copied)
            break;
    }
}

void receive_during_decode(void *cookie) noexcept {
    auto &rx = *static_cast<Receive *>(cookie);

    // Exactly one RX owner: foreground service otherwise, PendSV only while
    // foreground is inside FEC/vocoder and cannot touch the IQ snapshot.
    if (rx.decoding)
        receive(cookie);
}

int32_t service(void *cookie) noexcept {
    auto &rx = *static_cast<Receive *>(cookie);

    receive(cookie);

    InterruptGuard guard;

    if (rx.error)
        return -1;

    return rx.epoch == rx.pipeline->generation() ? 0 : AudioFlush;
}

int32_t speech(void *cookie, uint32_t *output, uint32_t capacity) noexcept {
    auto &rx = *static_cast<Receive *>(cookie);

    if (capacity % 3)
        return -1;

    if (rx.context->stop_requested())
        return 0;

    for (unsigned count = 0; count < capacity; count += 3) {
        if (rx.position == 160) {
            if (rx.context->stop_requested())
                return 0;

            const unsigned queued = rx.pipeline->queued();

            if (!queued)
                rx.playing = false;

            // One voice burst is 60 ms. Wait for all three frames on start
            // and after starvation instead of committing a 20 ms empty frame.
            if (!rx.playing && queued >= 3)
                rx.playing = true;

            if (!rx.playing) {
                for (unsigned i = count; i < capacity; ++i)
                    output[i] = 0;

                rx.previous = 0;
                return capacity;
            }

            uint32_t epoch;

            {
                InterruptGuard guard;

                rx.decoding = true;
            }

            rx.pipeline->decode(rx.pcm, epoch);

            {
                InterruptGuard guard;

                rx.decoding = false;
            }

            rx.position = 0;

            if (epoch != rx.epoch || rx.pipeline->generation() != rx.epoch) {
                for (unsigned i = count; i < capacity; ++i)
                    output[i] = 0;

                return capacity; // Resident service rejects and flushes this buffer.
            }
        }

        int32_t next = int32_t(rx.pcm[rx.position++]) * 2;

        if (next > 32767)
            next = 32767;

        if (next < -32768)
            next = -32768;

        for (int phase = 1; phase <= 3; ++phase) {
            const uint16_t value = int16_t(rx.previous + (next - rx.previous) * phase / 3);

            output[count + phase - 1] = uint32_t(value) | (uint32_t(value) << 16);
        }

        rx.previous = next;
    }

    return capacity;
}

}

int32_t live_rx(const DspContext *context, uint32_t *audio) noexcept {
    if (!context || !audio || !context->stop_requested || !context->publish ||
        !context->publish_signalling || !context->rx_start ||
        !context->rx_copy || !context->rx_stop || !context->audio_stream || !context->rx_set_worker)
        return -31;

    if (context->stop_requested())
        return 0;

    auto &pipeline = fresh_pipeline();

    if (!pipeline.init())
        return -30;

    Receive rx { context, &pipeline };

    if (!context->rx_set_worker(receive_during_decode, &rx))
        return -32;

    int32_t result = context->rx_start(ring);

    if (!result) {
        do {
            rx.epoch = pipeline.generation();
            rx.position = 160;
            rx.previous = 0;
            rx.playing = false;
            result = context->audio_stream(audio, speech, &rx, service);
        } while (result == AudioFlush && !context->stop_requested());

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
