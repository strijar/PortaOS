#pragma once

#include <cstdint>

namespace portaos::rffc5072 {

// Internal M0 service: RF bus owned; initialize only while M4 is parked. No antenna-bias control.

bool initialize() noexcept;

// Tunes bank 2, then enables mixer. Readback is not a PLL-lock guarantee.

bool configure(uint64_t lo_hz) noexcept;
void invalidate() noexcept;

}
