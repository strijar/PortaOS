#pragma once

#include <cstdint>

namespace portaos {

constexpr uint32_t AudioBlockWords = 1440;  // 60 ms at 24 kHz.
constexpr uint32_t AudioStrideWords = 1444; // Gap distinguishes a completed source from the next slot.
constexpr uint32_t AudioBufferWords = 3 * AudioStrideWords;

// Optional bounded work between DMA polls: 0=continue, AudioFlush=quiesce.
// Any other value is a service error. Never write published DMA buffers here.

constexpr int32_t            AudioFlush = 2;
using AudioService = int32_t (*)(void *) noexcept;
using AudioFill = int32_t    (*)(void *, uint32_t *, uint32_t) noexcept; // capacity words, 0=end, negative=error

// No GUI pointers cross cores. M4 callbacks live in resident Flash and are
// borrowed only for the duration of entry. Stop is cooperative, generation-bound.
struct DspContext {
    uint32_t abi, size, generation;
    bool     (*stop_requested)();
    void     (*publish)(uint32_t frames, uint32_t checksum);
    int32_t  (*audio_play)(const uint32_t *samples, uint32_t count);
    int32_t  (*audio_stream)(uint32_t *buffers, AudioFill fill, void *cookie, AudioService service);
};

struct DspStatus {
    uint32_t generation, running, frames, checksum;
    int32_t  result;
    uint32_t audio[4] {}; // Diagnostic snapshot, valid only after running becomes zero.
};

}
