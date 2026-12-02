#include "pipeline.hpp"
#include <new>

extern "C" const portaos::dmr::IQ16 dmr_iq_fixture[1536];

namespace portaos::dmr {

namespace {

alignas(Pipeline) uint8_t pipeline_storage[sizeof(Pipeline)];

uint32_t hash_word(uint32_t hash, uint32_t word, unsigned bytes) {
    for (unsigned byte = 0; byte < bytes; ++byte)
        hash = (hash ^ uint8_t(word >> (byte * 8))) * 16777619;
    return hash;
}

}

Pipeline &fresh_pipeline() {
    return *new (pipeline_storage) Pipeline;
}

int iq_self_test(bool (*stop)()) {
    auto &pipeline = fresh_pipeline();

    if (!pipeline.init())
        return -1;

    IQ8      input[Frontend::InputCount];
    uint32_t random = 1, hash = 2166136261;

    for (unsigned block = 0; block < 256; ++block) {
        if (stop()) {
            pipeline.reset();
            return 1;
        }

        for (auto &sample : input) {
            random ^= random << 13;
            random ^= random >> 17;
            random ^= random << 5;
            sample.i = int8_t(random);
            random ^= random << 13;
            random ^= random >> 17;
            random ^= random << 5;
            sample.q = int8_t(random);
        }

        const IQ16 iq = pipeline.block(input);

        hash = hash_word(hash, uint16_t(iq.i) | (uint32_t(uint16_t(iq.q)) << 16), 4);
    }

    if (hash != 0x3b3f8bf0 || pipeline.queued()) {
        pipeline.reset();
        return -2;
    }

    pipeline.reset();
    hash = 2166136261;

    unsigned frames = 0;

    for (const IQ16 iq : dmr_iq_fixture) {
        if (stop()) {
            pipeline.reset();
            return 1;
        }

        pipeline.sample(iq);

        while (pipeline.queued()) {
            int16_t  pcm[160];
            uint32_t generation;

            if (stop()) {
                pipeline.reset();
                return 1;
            }

            if (!pipeline.decode(pcm, generation) || generation != pipeline.generation()) {
                pipeline.reset();
                return -3;
            }

            for (int16_t sample : pcm)
                hash = hash_word(hash, uint16_t(sample), 2);

            ++frames;
        }
    }

    const bool passed = frames == 3 && !pipeline.overflow && pipeline.decoded == 3 && hash == 0x32b01950;

    pipeline.reset();
    return passed ? 0 : -3;
}

}
