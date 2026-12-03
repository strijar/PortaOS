#pragma once

#include <cstdint>
#include "system/dsp_abi.hpp"

namespace portaos {

// One outstanding command; stop_generation remains writable while M4 runs an
// app. M4 publishes parked only after the PSP bridge returns to resident Flash.

struct CoreLink {
    uint32_t     magic, m4_cpu, mhz, request, token, response, result;
    uint32_t     command, generation, running, entry, stack_begin, stack_end;
    uint32_t     stop_generation, frames, checksum;
    int32_t      dsp_result;
    uint8_t      build_id[20];
    uint32_t     audio[4];      // Source, control, configuration, I2S state before cleanup.
    uint32_t     mode;          // Start configuration: application-specific, DMR uses 1=live RX.
    uint32_t     rx_metrics[4]; // Max copy+DSP us/block, max copy us, backlog drops, unsafe copies.
    RxSignalling signalling;
    uint32_t     audio_metrics[4];
    uint32_t     rx_configuration, rx_configured; // M0 request / M4 ACK, reset on Start.
};

inline volatile CoreLink &core_link() noexcept {
    return *reinterpret_cast<volatile CoreLink *>(0x2000e000);
}

constexpr uint32_t CoreReady = 0x4d344f4b, PingMask = 0x50494e47;
constexpr uint32_t CorePing = 0, CoreStart = 1;

static_assert(sizeof(CoreLink) <= 256);
}
