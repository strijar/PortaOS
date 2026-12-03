#pragma once

#include "system/dsp_abi.hpp"

namespace portaos {

// SGPIO must be configured for receive and held disabled by the caller.
// Ring is borrowed until successful stop; only the DMA writes it.

int32_t rx_dma_start(uint32_t *ring) noexcept;
int32_t rx_dma_copy(uint32_t *snapshot, RxDmaStatus *status) noexcept;

// Finish timing one valid snapshot after PHY/signalling publication. Same RX owner.

void    rx_dma_processed() noexcept;

int32_t rx_dma_stop() noexcept;
bool    rx_dma_idle() noexcept;

}
