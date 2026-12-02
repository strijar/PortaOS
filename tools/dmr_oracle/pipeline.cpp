#include "apps/dmr_voice/pipeline.hpp"
#include "apps/dmr_voice/frames.hpp"
#include "apps/dmr_voice/ambe_fec.h"
#include "apps/dmr_voice/vocoder/decoder.hpp"
#include "fixture_paths.hpp"
#include "fixtures.hpp"
#include <cstring>
#include <new>

namespace {

using portaos::dmr::Pipeline;
using portaos::dmr::IQ8;
alignas(Pipeline) uint8_t storage[sizeof(Pipeline)];
Pipeline         *active;
bool              in_rx, wrong_context;
unsigned          calls, resets, expected_mask = 2, injection;
void              (*decode_hook)();
void              (*fec_hook)();
void              (*exception_hook)();
volatile unsigned exception_calls;
bool              hook_after;

uint32_t primask() {
    uint32_t value;

    asm volatile("mrs %0, primask" : "=r"(value));
    return value;
}

void check_context() {
    if (in_rx || (expected_mask < 2 && primask() != expected_mask))
        wrong_context = true;
}

void run_hook(void (*hook)()) {
    if (!hook)
        return;

    if (primask()) {
        hook(); // Logical interleaving for a caller that keeps IRQs masked.
        return;
    }

    const unsigned before = exception_calls;

    exception_hook = hook;
    *reinterpret_cast<volatile uint32_t *>(0xe000ed04) = 1u << 28;
    asm volatile("dsb\n isb" ::: "memory");

    if (exception_calls != before + 1)
        wrong_context = true;
}

intptr_t file_call(unsigned operation, const uintptr_t *args) {
    register unsigned         r0 asm("r0") = operation;
    register const uintptr_t *r1 asm("r1") = args;

    asm volatile("bkpt 0xab" : "+r"(r0) : "r"(r1) : "memory");
    return intptr_t(r0);
}

uint32_t hash_pcm(const int16_t *pcm, unsigned count, uint32_t hash = 2166136261) {
    for (unsigned j = 0; j < count; ++j) {
        hash = (hash ^ uint8_t(pcm[j])) * 16777619;
        hash = (hash ^ uint8_t(uint16_t(pcm[j]) >> 8)) * 16777619;
    }

    return hash;
}

bool zero(const int16_t (&pcm)[160]) {
    for (int16_t sample : pcm)
        if (sample)
            return false;

    return true;
}

bool empty(Pipeline &pipe) {
    int16_t  pcm[160];
    uint32_t generation;

    std::memset(pcm, 0x55, sizeof(pcm));
    return !pipe.queued() && !pipe.decode(pcm, generation) && zero(pcm);
}

dmr_burst_t voice(unsigned phase, uint64_t index, unsigned fixture = 0) {
    dmr_burst_t value {};

    value.timeslot = phase;
    value.first_sample_index = index;
    value.has_sync = 1;
    value.sync_kind = DMR_SYNC_MS_VOICE;

    for (unsigned bit = 0; bit < 216; ++bit) {
        const unsigned target = bit < 108 ? bit : bit + 48;
        const unsigned data = (dmr_frames[fixture * 3 + bit / 72][(bit % 72) / 8] >> (7 - bit % 8)) & 1;

        value.data[target / 8] |= data << (7 - target % 8);
    }

    return value;
}

void receive(Pipeline &pipe, const dmr_burst_t &burst) {
    in_rx = true;
    pipe.burst(burst);
    in_rx = false;
}

void reset(Pipeline &pipe) {
    in_rx = true;
    pipe.reset();
    in_rx = false;
}

unsigned drain(Pipeline &pipe, uint32_t &hash) {
    unsigned frames = 0;
    int16_t  pcm[160];
    uint32_t generation;

    while (pipe.queued()) {
        if (!pipe.decode(pcm, generation) || generation != pipe.generation())
            return 0;

        hash = hash_pcm(pcm, 160, hash);
        ++frames;
    }

    return frames;
}

uint32_t reference(unsigned count, bool alternate = false) {
    int16_t  pcm[160];
    uint8_t  codec[7];
    uint32_t hash = 2166136261;

    dmr_vocoder::reset();

    for (unsigned frame = 0; frame < count; ++frame) {
        const unsigned fixture = alternate ? (frame / 3) % 2 : 0;

        dmr_ambe_decode(dmr_frames[fixture * 3 + frame % 3], codec);
        dmr_vocoder::decode(codec, pcm);
        hash = hash_pcm(pcm, 160, hash);
    }

    return hash;
}

void inject_rx() {
    // Deterministic RX interleavings while foreground owns an in-flight
    // frame. This tests epoch ownership, not a physical SGPIO IRQ deadline.
    switch (injection) {
        case 0:
            reset(*active);
            break;
        case 1: {
            auto privacy = voice(1, 1152);

            privacy.has_sync = 0;
            std::memcpy(privacy.data, embedded[2][0], 33);
            receive(*active, privacy);
            break;
        }
        case 2:
            receive(*active, voice(1, 1152));
            break;
        case 3:
            for (unsigned i = 1; i <= 3; ++i)
                receive(*active, voice(1, i * 1152));
            break;
        case 4:
            reset(*active);
            receive(*active, voice(1, 0));
            break;
        case 5:
            in_rx = true;
            for (unsigned i = 0; i < 9600; ++i)
                active->sample({ 0, 0 });
            in_rx = false;
            break;
    }
}

}

// Linker wrapping keeps injection and context instrumentation out of firmware.
extern "C" void PendSV_Handler() {
    const auto hook = exception_hook;
    uint32_t   ipsr;

    asm volatile("mrs %0, ipsr" : "=r"(ipsr));
    exception_hook = nullptr;

    if (!hook || ipsr != 14) {
        wrong_context = true;
        return;
    }

    hook();
    ++exception_calls;
}

extern "C" void __real__ZN11dmr_vocoder5resetEv();
extern "C" void __real__ZN11dmr_vocoder6decodeEPKhPs(const uint8_t *, int16_t *);
extern "C" int  __real_dmr_ambe_decode(const uint8_t *, uint8_t *);

extern "C" void __wrap__ZN11dmr_vocoder5resetEv() {
    check_context();
    ++resets;
    __real__ZN11dmr_vocoder5resetEv();
}

extern "C" int __wrap_dmr_ambe_decode(const uint8_t *channel, uint8_t *codec) {
    check_context();

    const int  result = __real_dmr_ambe_decode(channel, codec);
    const auto hook = fec_hook;

    fec_hook = nullptr;

    run_hook(hook);

    return result;
}

void live_rx_decode_probe();

extern "C" void __wrap__ZN11dmr_vocoder6decodeEPKhPs(const uint8_t *codec, int16_t *pcm) {
    live_rx_decode_probe();
    check_context();
    ++calls;

    const auto hook = decode_hook;

    decode_hook = nullptr;

    if (hook && !hook_after)
        run_hook(hook);

    __real__ZN11dmr_vocoder6decodeEPKhPs(codec, pcm);

    if (hook && hook_after)
        run_hook(hook);
}

int pipeline_test() {
    auto &pipe = *new (storage) Pipeline;
    IQ8   input[128];

    active = &pipe;

    for (unsigned fixture = 0; fixture < 2; ++fixture) {
        uint8_t  codec[7];
        int16_t  pcm[160];
        uint32_t expected = 2166136261;

        dmr_vocoder::reset();

        for (unsigned frame = 0; frame < 3; ++frame) {
            if (dmr_ambe_decode(dmr_frames[fixture * 3 + frame], codec) != 0)
                return 80;

            dmr_vocoder::decode(codec, pcm);
            expected = hash_pcm(pcm, 160, expected);
        }

        if (!pipe.init())
            return 81;

        std::memset(input, 0, sizeof(input));

        for (unsigned i = 0; i < 384; ++i)
            pipe.block(input);

        const uintptr_t open[] = { uintptr_t(fixture_paths[fixture]), 1, std::strlen(fixture_paths[fixture]) };
        const intptr_t  handle = file_call(1, open);

        if (handle < 0)
            return 82;

        unsigned blocks = 0, frames = 0;
        uint32_t hash = 2166136261;

        for (;;) {
            const uintptr_t read[] = { uintptr_t(handle), uintptr_t(input), sizeof(input) };
            const intptr_t  remainder = file_call(6, read);

            if (remainder == sizeof(input))
                break;

            if (remainder)
                return 83;

            in_rx = true;
            pipe.block(input);
            in_rx = false;
            ++blocks;
            frames += drain(pipe, hash);
        }

        const uintptr_t close = handle;

        if (file_call(2, &close))
            return 84;

        if (blocks != 1536 || frames != 3 || pipe.decoded != 3 || hash != expected || wrong_context)
            return 85;
    }

    const uint32_t first = reference(1), two_bursts = reference(6), three_bursts = reference(9), wrapped = reference(60, true);
    uint32_t       hash = 2166136261, generation;
    int16_t        pcm[160];

    reset(pipe);
    const unsigned before = calls;

    receive(pipe, voice(1, 0));
    receive(pipe, voice(2, 576));

    if (pipe.queued() != 3 || calls != before || pipe.decoded || !(pipe.signalling().flags & portaos::RxCallActive))
        return 86;

    if (drain(pipe, hash) != 3 || hash != 0x32b01950 || !empty(pipe))
        return 87;

    receive(pipe, voice(1, 3456)); // Gap resets vocoder history before new voice.
    hash = 2166136261;

    if (drain(pipe, hash) != 3 || hash != 0x32b01950)
        return 92;

    auto header = voice(1, 4608);

    header.sync_kind = DMR_SYNC_BS_DATA;
    std::memcpy(header.data, headers[0], 33);
    receive(pipe, header);

    if (!empty(pipe) || !pipe.call.valid || pipe.call.source != 2500693 || !(pipe.signalling().flags & portaos::RxCallActive))
        return 93;

    header.first_sample_index += 1152;
    std::memcpy(header.data, headers[5], 33);
    receive(pipe, header);

    if (!empty(pipe) || pipe.call.valid || (pipe.signalling().flags & (3 | portaos::RxCallActive)))
        return 94;

    reset(pipe);
    receive(pipe, voice(1, 0));

    for (unsigned i = 0; i < 2457600 / 2 / portaos::dmr::Frontend::InputCount; ++i)
        pipe.sample({ 0, 0 });

    if ((pipe.signalling().flags & portaos::RxCallActive) || !empty(pipe))
        return 107;

    reset(pipe);
    auto broken = voice(1, 0);

    broken.data[0] ^= 0x88;
    broken.data[1] ^= 0x88;
    receive(pipe, broken);
    const auto     old_generation = pipe.generation();
    const unsigned before_bad = calls;

    if (!pipe.decode(pcm, generation) || !zero(pcm) || pipe.queued() != 2 ||
        pipe.generation() != old_generation || calls != before_bad)
        return 90;

    reset(pipe);
    receive(pipe, broken);
    injection = 4;
    fec_hook = inject_rx;

    if (pipe.decode(pcm, generation) || !zero(pcm) || pipe.queued() != 3)
        return 106; // Failed old FEC must not discard the new call's burst.

    hash = 2166136261;

    if (drain(pipe, hash) != 3 || hash != 0x32b01950)
        return 107;

    reset(pipe);

    for (unsigned burst = 0; burst < 3; ++burst)
        receive(pipe, voice(1, burst * 1152));

    if (pipe.queued() != 9 || pipe.overflow)
        return 95;

    receive(pipe, voice(1, 3456));

    if (!pipe.overflow || pipe.queued() != 9)
        return 96;

    reset(pipe);
    hash = 2166136261;

    for (unsigned batch = 0; batch < 10; ++batch) {
        receive(pipe, voice(1, (batch * 2) * 1152, 0));
        receive(pipe, voice(1, (batch * 2 + 1) * 1152, 1));

        if (drain(pipe, hash) != 6 || pipe.overflow)
            return 97;
    }

    if (hash != wrapped || pipe.decoded != 60)
        return 98;

    // Unmasked interleavings enter an actual PendSV exception at deterministic
    // decode boundaries. Masked cases check logical generation changes only.
    const uint32_t saved_mask = primask();
    const uint32_t enabled = *reinterpret_cast<volatile uint32_t *>(0xe000e100);

    *reinterpret_cast<volatile uint32_t *>(0xe000e180) = 0xffffffff;
    *reinterpret_cast<volatile uint32_t *>(0xe000e280) = 0xffffffff;

    for (unsigned mask = 0; mask <= 1; ++mask) {
        asm volatile("msr primask, %0" ::"r"(mask) : "memory");
        expected_mask = mask;

        for (unsigned after = 0; after <= 1; ++after) {
            for (injection = 0; injection <= 5; ++injection) {
                reset(pipe);
                receive(pipe, voice(1, 0));
                const uint32_t epoch = pipe.generation();
                const unsigned resets_before = resets;

                decode_hook = inject_rx;
                hook_after = after;
                const bool valid = pipe.decode(pcm, generation);

                if (wrong_context || primask() != mask || generation != epoch ||
                    resets != resets_before + 1 || valid != (injection == 2 || injection == 3))
                    return 99;

                if (valid) {
                    hash = hash_pcm(pcm, 160);

                    const unsigned pending = injection == 3 ? 8 : 5;

                    if (hash != first || pipe.queued() != pending || pipe.generation() != epoch ||
                        drain(pipe, hash) != pending || hash != (injection == 3 ? three_bursts : two_bursts))
                        return 100;
                } else {
                    if (!zero(pcm) || pipe.decoded || pipe.generation() == epoch)
                        return 101;

                    if (injection == 3 && !pipe.overflow)
                        return 102;

                    if (injection != 4 && !empty(pipe))
                        return 103;

                    if (injection == 4) {
                        hash = 2166136261;

                        if (drain(pipe, hash) != 3 || hash != 0x32b01950)
                            return 104; // Old decode must not corrupt the new call.
                    }
                }
            }
        }
    }

    expected_mask = 2;
    asm volatile("cpsid i" ::: "memory");
    *reinterpret_cast<volatile uint32_t *>(0xe000e100) = enabled;
    asm volatile("msr primask, %0" ::"r"(saved_mask) : "memory");
    reset(pipe);
    return wrong_context || exception_calls != 12 || pipe.overflow || !empty(pipe) ? 105 : 0;
}
