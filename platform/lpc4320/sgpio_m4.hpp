#pragma once

#include <cstdint>

namespace portaos {

// Pre-r6 only. Caller must establish CPLD/sample-clock/RF prerequisites.
// These functions never program CPLD or enable RF TX.

int32_t rx_start(uint32_t *ring) noexcept;
int32_t rx_stop() noexcept;
bool    sgpio_idle() noexcept;

}
