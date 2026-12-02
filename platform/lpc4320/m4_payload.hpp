#pragma once

#include "system/dsp_abi.hpp"
#include <cstdint>

namespace portaos {

bool dsp_parked() noexcept;
bool dsp_start(uint32_t entry, uint32_t stack_begin, uint32_t stack_end, uint32_t mode = 0) noexcept;
bool dsp_stop() noexcept;

// Reset live DMR after RF tuning; waits for RX-owner ACK, never parks M4.

bool dsp_rx_configure() noexcept;
bool dsp_status(DspStatus *status) noexcept;

}
