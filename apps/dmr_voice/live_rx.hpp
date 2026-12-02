#pragma once

#include "system/dsp_abi.hpp"

namespace portaos::dmr {

// M4 only; caller has prepared/enabled the RF/ADC and audio clock paths.
// PendSV owns RX like Mayhem RX thread; foreground decodes; DMA IRQ outputs PCM.
int32_t live_rx(const DspContext *context, int16_t *audio) noexcept;

}
