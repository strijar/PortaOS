#pragma once

#include <cstdint>

namespace portaos::audio {

// M0 only. Returns 1=WM8731, 2=AK4951; negative values are failures.

int32_t prepare() noexcept;
bool    volume(uint32_t level) noexcept; // 0=mute, 1..10=-54..0 dB.
void    shutdown() noexcept;             // After M4 DMA has stopped.

}
