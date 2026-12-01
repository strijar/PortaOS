#pragma once

#include <cstdint>

namespace portaos {

// One outstanding request, M0 writer / M4 responder. No payload pointers.
// This fixed ETB reservation is excluded from both app and kernel allocators.
struct CoreLink {
    uint32_t magic, m4_cpu, mhz, request, token, response, result;
};

inline volatile CoreLink &core_link() noexcept {
    return *reinterpret_cast<volatile CoreLink *>(0x2000e000);
}

constexpr uint32_t CoreReady = 0x4d344f4b, PingMask = 0x50494e47;

static_assert(sizeof(CoreLink) <= 256);
}
