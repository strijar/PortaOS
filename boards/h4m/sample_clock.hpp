#pragma once

#include <cstdint>

namespace portaos::sample_clock {

// M0 only, pre-r6 Si5351C: DMR sample clocks and 40 MHz IF clocks.
// VAA must already be on. No RF power or CPLD writes here.
// Caller must stop M4 RX before stop/reconfiguration. 0=OK, negative=error.

int32_t prepare() noexcept;
bool    stop() noexcept;

}
