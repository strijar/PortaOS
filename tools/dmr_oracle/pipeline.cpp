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

bool silent(const Pipeline &pipe) {
    if (pipe.ready)
        return false;
    for (int16_t sample : pipe.pcm)
        if (sample)
            return false;
    return true;
}

dmr_burst_t voice(unsigned phase, uint64_t index) {
    dmr_burst_t value {};

    value.timeslot = phase;
    value.first_sample_index = index;
    value.has_sync = 1;
    value.sync_kind = DMR_SYNC_MS_VOICE;
    for (unsigned bit = 0; bit < 216; ++bit) {
        const unsigned target = bit < 108 ? bit : bit + 48;
        const unsigned data = (dmr_frames[bit / 72][(bit % 72) / 8] >> (7 - bit % 8)) & 1;
        value.data[target / 8] |= data << (7 - target % 8);
    }
    return value;
}

}

int pipeline_test() {
    auto &pipe = *new (storage) Pipeline;
    IQ8   input[128];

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
            pipe.block(input);
            ++blocks;
            if (pipe.ready) {
                hash = hash_pcm(pipe.pcm, 480, hash);
                frames += 3;
                pipe.consume();
            }
        }
        const uintptr_t close = handle;

        if (file_call(2, &close))
            return 84;
        if (blocks != 1536 || frames != 3 || pipe.decoded != 3 || hash != expected)
            return 85;
    }

    pipe.reset();
    pipe.burst(voice(1, 0));
    if (!pipe.ready || hash_pcm(pipe.pcm, 480) != 0x32b01950)
        return 86;
    pipe.burst(voice(2, 576));
    if (!pipe.ready || hash_pcm(pipe.pcm, 480) != 0x32b01950)
        return 87;

    auto privacy = voice(1, 1152);
    privacy.has_sync = 0;
    std::memcpy(privacy.data, embedded[2][0], 33);
    pipe.burst(privacy);
    if (!pipe.call.privacy || !silent(pipe))
        return 88;

    pipe.reset();
    if (!silent(pipe))
        return 89;
    pipe.burst(voice(1, 0));
    auto broken = voice(1, 1152);
    broken.data[0] ^= 0x88;
    broken.data[1] ^= 0x88;
    pipe.burst(broken);
    if (!silent(pipe))
        return 90;

    pipe.reset();
    pipe.burst(voice(1, 0));
    for (unsigned j = 0; j < portaos::dmr::CallInfo::Timeout; ++j)
        pipe.sample({ 0, 0 });
    if (pipe.call.phase || !silent(pipe))
        return 91;

    pipe.reset();
    pipe.burst(voice(1, 0));
    pipe.consume();
    pipe.burst(voice(1, 3456)); // Gap resets vocoder history before new voice.
    if (!pipe.ready || hash_pcm(pipe.pcm, 480) != 0x32b01950)
        return 92;

    auto header = voice(1, 4608);
    header.sync_kind = DMR_SYNC_BS_DATA;
    std::memcpy(header.data, headers[0], 33);
    pipe.burst(header);
    if (!silent(pipe) || !pipe.call.valid || pipe.call.source != 2500693)
        return 93;
    header.first_sample_index += 1152;
    std::memcpy(header.data, headers[5], 33);
    pipe.burst(header);
    if (!silent(pipe) || pipe.call.valid || pipe.call.phase)
        return 94;
    pipe.reset();
    pipe.burst(voice(1, 0));
    pipe.burst(voice(1, 1152));
    if (!pipe.overflow || !silent(pipe))
        return 95;
    pipe.reset();
    if (pipe.overflow || !silent(pipe))
        return 96;
    return 0;
}
