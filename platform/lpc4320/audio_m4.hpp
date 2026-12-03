#pragma once

#include <cstdint>
#include "system/dsp_abi.hpp"

namespace portaos {

// Packed stereo PCM16, 24 kHz. M0 prepares clocks/codec before calling Start.
// Return 0=played, 1=cancelled, 2=flushed (stream only), negative=error.
// Flush returns only after DMA quiesce and buffer clear; -4 leaves RAM owned.

int32_t audio_play(const uint32_t *samples, uint32_t count) noexcept;
int32_t audio_stream(uint32_t *buffers, AudioFill fill, void *cookie, AudioService service = nullptr) noexcept;

// Live RX: mono PCM16/8 kHz, 640 samples; DMA IRQ interpolates to stereo/24 kHz.
// Empty input waits for prebuffer. Flush clears PCM in place; only Stop/error
// quiesce DMA and release memory. Service must be bounded and must not process IQ.

int32_t audio_pcm_rx(int16_t *samples, AudioPcmFill fill, void *cookie, AudioService service) noexcept;
void    audio_pcm_reset() noexcept;
void    audio_dma_irq() noexcept;
bool    audio_idle() noexcept;

}
