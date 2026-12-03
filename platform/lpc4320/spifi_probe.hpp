#pragma once

#include <cstdint>

namespace portaos {

struct SpifiProbe {
    uint32_t limit;
    uint32_t control;
    uint32_t command;
    uint32_t cached_cycles;
    uint32_t uncached_cycles;
    uint32_t cached_hash;
    uint32_t uncached_hash;
};

// Read-only probe, called after DWT starts, before input IRQs are enabled.

void spifi_probe(SpifiProbe &result) noexcept;

}
