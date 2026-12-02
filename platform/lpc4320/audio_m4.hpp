#pragma once

#include <cstdint>
#include "system/dsp_abi.hpp"

namespace portaos {

// Packed stereo PCM16, 24 kHz. M0 prepares clocks/codec before calling Start.
// Return 0=played, 1=cancelled, 2=flushed (stream only), negative=error.
// Flush returns only after DMA quiesce and buffer clear; -4 leaves RAM owned.
int32_t audio_play(const uint32_t *samples, uint32_t count) noexcept;
int32_t audio_stream(uint32_t *buffers, AudioFill fill, void *cookie, AudioService service = nullptr) noexcept;
// Live RX: DMA IRQ2 must already be enabled by RX. PCM starvation outputs zero.
int32_t audio_stream_rx(uint32_t *buffers, AudioFill fill, void *cookie, AudioService service) noexcept;
void audio_dma_irq() noexcept;
bool    audio_idle() noexcept;

}
