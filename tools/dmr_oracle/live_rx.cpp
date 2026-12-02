#include "apps/dmr_voice/live_rx.hpp"
#include "platform/lpc4320/platform.hpp"
#include <cstdint>
#include <cstring>
#include "fixture_paths.hpp"

namespace {

portaos::RxWorker worker;
void             *worker_cookie;
unsigned          scenario, copies, streams, stops, copy_calls, decode_probes;
bool              cancelled, failed, attached;
uint32_t          missed, published_blocks, published_missed;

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

    if (scenario == 5) {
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

int32_t stream(uint32_t *audio, portaos::AudioFill fill, void *cookie, portaos::AudioService service) {
    ++streams;

    if (scenario == 7)
        return -8; // Resident audio IRQ failure must remain distinguishable.

    if (scenario == 5) {
        while (!eof) {
            const unsigned before = copy_calls;

            worker(worker_cookie);
            failed |= before != copy_calls; // RX must not preempt foreground service.

            const int action = service(cookie);

            if (action)
                return action == portaos::AudioFlush ? action : -7;
        }

        const int action = service(cookie);

        if (action)
            return action;

        uint32_t hash = 2166136261;

        for (unsigned block = 0; block < 6; ++block) {
            failed |= fill(cookie, audio, portaos::AudioBlockWords) != int32_t(portaos::AudioBlockWords);
            failed |= service(cookie) != 0;

            for (unsigned i = 0; i < portaos::AudioBlockWords; ++i)
                for (unsigned byte = 0; byte < 4; ++byte)
                    hash = (hash ^ uint8_t(audio[i] >> (byte * 8))) * 16777619;
        }

        // Original Mayhem reference.pcm, first 3 AMBE frames, gain x2,
        // 8->24 kHz interpolation and identical left/right channels.
        failed |= hash != 0xc6ccc60d;
        failed |= fill(cookie, audio, portaos::AudioBlockWords) != int32_t(portaos::AudioBlockWords);

        for (unsigned i = 0; i < portaos::AudioBlockWords; ++i)
            failed |= audio[i] != 0; // Exhausted AMBE queue re-enters prebuffer.

        cancelled = true;
        failed |= fill(cookie, audio, portaos::AudioBlockWords) != 0;
        return 1;
    }

    for (unsigned step = 0; step < 1024; ++step) {
        const unsigned before = copy_calls;

        worker(worker_cookie);
        failed |= before != copy_calls;

        const int action = service(cookie);

        if (action)
            return action == portaos::AudioFlush ? action : -7;

        for (unsigned i = 0; i < portaos::AudioBlockWords; ++i)
            audio[i] = 0x12345678;

        const int32_t count = fill(cookie, audio, portaos::AudioBlockWords);

        if (cancelled) {
            failed |= count != 0;
            return 1;
        }

        failed |= count != int32_t(portaos::AudioBlockWords);

        for (unsigned i = 0; i < portaos::AudioBlockWords; ++i)
            failed |= audio[i] != 0;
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
    if (!attached || scenario != 5)
        return;

    const unsigned before = copy_calls;

    worker(worker_cookie);
    failed |= copy_calls == before;
    ++decode_probes;
}

extern "C" int32_t dsp_entry(const portaos::DspContext *);

int live_rx_test() {
    for (scenario = 0; scenario < 8; ++scenario) {
        copies = streams = stops = missed = published_blocks = published_missed = copy_calls = decode_probes = 0;
        cancelled = failed = attached = false;
        signalling = {};

        eof = false;

        if (scenario == 5) {
            const uintptr_t args[] = { uintptr_t(fixture_paths[0]), 1, std::strlen(fixture_paths[0]) };

            handle = file_call(1, args);

            if (handle < 0)
                return 115;
        }

        portaos::DspContext context { 2, sizeof(portaos::DspContext), 1, stop_requested, publish, nullptr, stream, start, copy, stop, attach, 1, publish_signalling };

        // Live voice streams PCM; one-shot audio must never be called.
        context.audio_play = [](const uint32_t *, uint32_t) -> int32_t {
            failed = true;
            return -1;
        };

        const int32_t result = dsp_entry(&context);

        if (scenario == 5) {
            const uintptr_t close = uintptr_t(handle);

            if (file_call(2, &close))
                return 115;
        }

        if (scenario == 5 && (!signalling.bursts || !signalling.voice_sync || !signalling.accepted || decode_probes != 3))
            return 119;

        const int32_t expected = scenario == 2 ? -43 : scenario == 3 ? -46
                                                   : scenario == 7   ? -58
                                                   : scenario == 4   ? -60
                                                                     : 0;

        if (result != expected || failed || attached || stops != 1 ||
            (streams != (scenario == 3 ? 0u : scenario == 1 ? 2u
                                                            : 1u)) ||
            (scenario == 1 && published_missed != 1) || (scenario < 2 && published_blocks != 3))
            return 110 + scenario;
    }

    return 0;
}
