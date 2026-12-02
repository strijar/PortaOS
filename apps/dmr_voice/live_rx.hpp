#pragma once

#include "system/dsp_abi.hpp"

namespace portaos::dmr {

// M4 only; caller has prepared/enabled the RF/ADC and audio clock paths.
// Foreground receives IQ; PendSV takes RX only during decode; DMA IRQ outputs PCM.
int32_t live_rx(const DspContext *context, uint32_t *audio) noexcept;

}
