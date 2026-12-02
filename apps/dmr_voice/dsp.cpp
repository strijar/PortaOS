#include "system/dsp_abi.hpp"
#include "live_rx.hpp"

namespace {

alignas(4) int16_t audio_samples[portaos::AudioPcmSamples];

}

extern "C" int32_t dsp_entry(const portaos::DspContext *context) {
    if (!context || context->abi != 2 || context->size != sizeof(*context) ||
        context->mode != 1 || !context->stop_requested ||
        ((*reinterpret_cast<volatile uint32_t *>(0xe000ed00) >> 4) & 0xfff) != 0xc24)
        return -1;

    if (context->stop_requested())
        return 0;

    return portaos::dmr::live_rx(context, audio_samples);
}
