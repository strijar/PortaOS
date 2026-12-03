#pragma once

#include <cstdint>

namespace portaos {

struct RamProbe {
    uint32_t passed; // Bits 0/1/2: AHB0/AHB1/ETB; set only after readback.
    uint32_t failed_address;
    uint32_t expected;
    uint32_t actual;
};

static_assert(sizeof(RamProbe) == 16, "Early startup reserves four words for the probe result");

extern "C" RamProbe ram_probe;

}

// The result must be in local SRAM when AHB is destructively tested.
// May run before data/bss initialization: no global state or constructors.

extern "C" bool portaos_ram_probe(portaos::RamProbe *result) noexcept;
