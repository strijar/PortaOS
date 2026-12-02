#include "apps/dmr_voice/live_rx.hpp"
#include "platform/lpc4320/platform.hpp"
#include <cstdint>
#include <cstring>
#include "fixture_paths.hpp"
#include "platform/lpc4320/pcm_ring.hpp"

namespace {

portaos::RxWorker worker;
void             *worker_cookie;
unsigned          scenario, copies, streams, stops, copy_calls, decode_probes;
bool              cancelled, failed, attached;
uint32_t          missed, published_blocks, published_missed, configuration, configured;

intptr_t handle;
bool     eof;

intptr_t file_call(unsigned operation, const uintptr_t *args) {
    register unsigned         r0 asm("r0") = operation;
    register const uintptr_t *r1 asm("r1") = args;

    asm volatile("bkpt 0xab" : "+r"(r0) : "r"(r1) : "memory");
    return intptr_t(r0);
}

bool stop_requested() {
    return cancelled;
}

void publish(uint32_t blocks, uint32_t lost) {
    published_blocks = blocks;
    published_missed = lost;
}

bool attach(portaos::RxWorker fn, void *cookie) {
    attached = true;
    worker = fn;
    worker_cookie = cookie;
    return true;
}

int32_t start(uint32_t *) {
    return scenario == 3 ? -6 : 0;
}

int32_t copy(uint32_t *snapshot, portaos::RxDmaStatus *status) {
    ++copy_calls;
    *status = { copies, missed, 0 };

    if (scenario == 2)
        return -3;

    if ((scenario == 5 || scenario == 8)) {
        if (copies < 24) {
            std::memset(snapshot, 0, portaos::RxDmaBlockWords * 4);
            ++copies;
            return 1;
        }

        if (eof) {
            return 0;
        }

        const uintptr_t args[] = { uintptr_t(handle), uintptr_t(snapshot), portaos::RxDmaBlockWords * 4 };
        const intptr_t  remainder = file_call(6, args);

        if (remainder < 0 || remainder > intptr_t(portaos::RxDmaBlockWords * 4)) {
            failed = eof = true;
            return -2;
        }

        eof = remainder != 0;

        if (eof)
            std::memset(reinterpret_cast<uint8_t *>(snapshot) + portaos::RxDmaBlockWords * 4 - remainder, 0, remainder);

        if (remainder == intptr_t(portaos::RxDmaBlockWords * 4))
            return 0;

        ++copies;
        return 1;
    }

    if (copies >= 3) {
        if (scenario == 1 && !missed) {
            ++missed;
            status->missed = missed;
        } else
            cancelled = true;

        return 0;
    }

    for (unsigned i = 0; i < portaos::RxDmaBlockWords; ++i)
        snapshot[i] = 0;

    ++copies;

    if (scenario == 6)
        cancelled = true; // Stop after the block-boundary check, during copy.

    return 1;
}

int32_t stop() {
    attached = false;
    worker = nullptr;
    ++stops;
    return scenario == 4 ? -5 : 0;
}

int32_t stream(int16_t *audio, portaos::AudioPcmFill fill, void *cookie, portaos::AudioService service) {
    ++streams;

    if (scenario == 7)
        return -8; // Resident audio IRQ failure must remain distinguishable.

    if ((scenario == 5 || scenario == 8)) {
        while (!eof) {
            const unsigned before = copy_calls;

            worker(worker_cookie);
            failed |= before == copy_calls; // RX owns processing even outside decode.

            const int action = service(cookie);

            if (action && action != portaos::AudioFlush)
                return -7;
        }

        const int action = service(cookie);

        if (action)
            return action;

        if (scenario == 8) {
            // Retune arrives while the first old frame is inside the vocoder.
            failed |= fill(cookie, audio, portaos::AudioPcmFrame) != 0;
            failed |= configured != 1 || service(cookie) != portaos::AudioFlush;
            failed |= fill(cookie, audio, portaos::AudioPcmFrame) != 0;
            failed |= streams != 1 || stops != 0;

            const uintptr_t close = uintptr_t(handle);

            failed |= file_call(2, &close) != 0;

            const uintptr_t open[] = { uintptr_t(fixture_paths[0]), 1, std::strlen(fixture_paths[0]) };

            handle = file_call(1, open);
            failed |= handle < 0;
            copies = 0;
            eof = false;
            worker(worker_cookie);
            failed |= !eof;

            const int next_action = service(cookie);

            failed |= next_action != 0 && next_action != portaos::AudioFlush;
        }

        portaos::PcmRing pcm;
        uint32_t         hash = 2166136261;

        pcm.reset(audio);

        for (unsigned frame = 0; frame < 3; ++frame) {
            failed |= fill(cookie, pcm.write_frame(), portaos::AudioPcmFrame) != int32_t(portaos::AudioPcmFrame);
            failed |= service(cookie) != 0;
            pcm.commit();
        }

        // Three real frames (60 ms) must not start an 80 ms PCM prebuffer.
        for (unsigned i = 0; i < 96; ++i)
            failed |= pcm.sample24k() != 0;

        failed |= fill(cookie, pcm.write_frame(), portaos::AudioPcmFrame) != 0;

        // The fixture contains three voice frames; pad the fourth frame only
        // in this test to exercise output through the actual interpolator.
        auto *padding = pcm.write_frame();

        for (unsigned i = 0; i < portaos::AudioPcmFrame; ++i)
            padding[i] = 0;

        pcm.commit();

        for (unsigned i = 0; i < 3 * 160 * 3; ++i) {
            const uint32_t word = uint32_t(uint16_t(pcm.sample24k())) * 0x10001u;

            for (unsigned byte = 0; byte < 4; ++byte)
                hash = (hash ^ uint8_t(word >> (byte * 8))) * 16777619;
        }

        failed |= hash != 0x86f514f5;

        cancelled = true;
        failed |= fill(cookie, audio, portaos::AudioPcmFrame) != 0;
        return 1;
    }

    for (unsigned step = 0; step < 1024; ++step) {
        const unsigned before = copy_calls;

        worker(worker_cookie);
        failed |= before == copy_calls;

        const int action = service(cookie);

        if (action && action != portaos::AudioFlush)
            return -7;

        for (unsigned i = 0; i < portaos::AudioPcmFrame; ++i)
            audio[i] = 0x5678;

        const int32_t count = fill(cookie, audio, portaos::AudioPcmFrame);

        if (cancelled) {
            failed |= count != 0;
            return 1;
        }

        failed |= count != 0;

        for (unsigned i = 0; i < portaos::AudioPcmFrame; ++i)
            failed |= audio[i] != 0x5678; // No AMBE frame: leave unpublished storage alone.
    }

    failed = true;
    return -1;
}

portaos::RxSignalling signalling;

void publish_signalling(const portaos::RxSignalling *value) {
    signalling = *value;
}

}

// Peripheral/decoder oracle uses a mocked RX service; real PendSV/IRQ2 and
// cancellation are tested separately by test_rx_dma.py.
namespace portaos {

void rx_worker_notify() noexcept {
}

}

// Called at the actual vocoder boundary by the oracle wrapper. The RX worker
// must now be enabled, unlike during foreground service and PCM interpolation.
void live_rx_decode_probe() {
    if (!attached || (scenario != 5 && scenario != 8))
        return;

    const unsigned before = copy_calls;

    if (scenario == 8 && !configuration)
        ++configuration;

    worker(worker_cookie);
    failed |= copy_calls == before;
    ++decode_probes;
}

extern "C" int32_t dsp_entry(const portaos::DspContext *);

int live_rx_test() {
    for (scenario = 0; scenario < 9; ++scenario) {
        copies = streams = stops = missed = published_blocks = published_missed = copy_calls = decode_probes = configuration = configured = 0;
        cancelled = failed = attached = false;
        signalling = {};

        eof = false;

        if ((scenario == 5 || scenario == 8)) {
            const uintptr_t args[] = { uintptr_t(fixture_paths[0]), 1, std::strlen(fixture_paths[0]) };

            handle = file_call(1, args);

            if (handle < 0)
                return 115;
        }

        portaos::DspContext context { 2, sizeof(portaos::DspContext), 1, stop_requested, publish, nullptr, nullptr, start, copy, stop, attach, 1, publish_signalling, stream, []() noexcept {}, []() noexcept { return configuration; }, [](uint32_t sequence) noexcept {
                failed |= sequence != configuration || signalling.flags || signalling.color_code != -1 || signalling.source;
                configured = sequence; } };

        // Live voice streams PCM; one-shot audio must never be called.
        context.audio_play = [](const uint32_t *, uint32_t) -> int32_t {
            failed = true;
            return -1;
        };

        const int32_t result = dsp_entry(&context);

        if ((scenario == 5 || scenario == 8)) {
            const uintptr_t close = uintptr_t(handle);

            if (file_call(2, &close))
                return 115;
        }

        if ((scenario == 5 || scenario == 8) && (decode_probes != (scenario == 8 ? 4u : 3u)))
            return 119;

        const int32_t expected = scenario == 2 ? -43 : scenario == 3 ? -46
                                                   : scenario == 7   ? -58
                                                   : scenario == 4   ? -60
                                                                     : 0;

        if (result != expected || failed || attached || stops != 1 ||
            (streams != (scenario == 3 ? 0u : 1u)) ||
            (scenario == 1 && published_missed != 1) || (scenario < 2 && published_blocks != 3))
            return 110 + scenario;
    }

    return 0;
}
