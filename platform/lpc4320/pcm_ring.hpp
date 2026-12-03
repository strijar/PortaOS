/* PCM prebuffer/interpolation adapted from Mayhem fd78b3b159f108d866931038dfdb2c6832ea447f,
 * firmware/baseband/dmr/voice_pcm.hpp.
 * Copyright (C) 2026 Belousov Oleg aka R1CBU
 * GPL-2.0-or-later; see licenses/GPL-2.0.txt.
 */

#pragma once

#include "system/dsp_abi.hpp"

namespace portaos {

// One foreground producer, one audio IRQ consumer on M4. The producer writes
// a whole unpublished frame with IRQs enabled, then masks IRQs for commit().
// Reset only while audio IRQ is disabled. No application callback from IRQ.

class PcmRing {
  public:
    void reset(int16_t *storage) noexcept {
        storage_ = storage;
        clear();
    }

    void clear() noexcept {
        head_ = tail_ = count_ = phase_ = underruns_ = 0;
        previous_ = next_ = 0;
        playing_ = false;
    }

    int16_t *write_frame() noexcept {
        return AudioPcmSamples - count_ >= AudioPcmFrame ? storage_ + head_ : nullptr;
    }

    void commit() noexcept {
        head_ = (head_ + AudioPcmFrame) % AudioPcmSamples;
        count_ += AudioPcmFrame;
    }

    int16_t sample24k() noexcept {
        if (phase_ == 0) {
            if (!playing_ && count_ == AudioPcmSamples)
                playing_ = true;

            previous_ = next_;

            if (playing_ && count_) {
                next_ = storage_[tail_];
                tail_ = (tail_ + 1) % AudioPcmSamples;
                --count_;
            } else {
                if (playing_)
                    ++underruns_;

                next_ = 0;
                playing_ = false;
            }
        }

        const int16_t value = previous_ + (next_ - previous_) * int32_t(phase_ + 1) / 3;

        phase_ = (phase_ + 1) % 3;
        return value;
    }

    uint32_t underruns() const noexcept {
        return underruns_;
    }

  private:
    int16_t          *storage_;
    unsigned          head_, tail_, phase_;
    volatile unsigned count_;
    uint32_t          underruns_;
    int32_t           previous_, next_;
    bool              playing_;
};

}
