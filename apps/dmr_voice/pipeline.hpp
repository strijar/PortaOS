#pragma once

#include "frontend.hpp"
#include "call_info.hpp"
#include "receiver.h"
#include "system/dsp_abi.hpp"

namespace portaos::dmr {

// One M4 RX producer calls sample/block/burst/reset; one foreground consumer
// calls decode. RX may preempt decode, but must not reenter itself. init/reset
// from foreground require RX quiescence. Only one Pipeline may use the vocoder.

class Pipeline {
  public:
    bool         init(bool audio = true);
    RxSignalling signalling() const;
    void         reset();
    void         sample(IQ16 iq);
    IQ16         block(const IQ8 *input);
    void         burst(const dmr_burst_t &value);
    bool         decode(int16_t (&pcm)[160], uint32_t &generation);
    unsigned     queued() const;
    uint32_t     generation() const;

    // decode returns one frame, never calls GUI/audio, and leaves IRQ masking
    // as it was on entry. False gives zero PCM. A returned generation must be
    // checked before publishing PCM; a later generation change requires flush.

    CallInfo call;
    bool     overflow = false;
    unsigned decoded = 0;

  private:
    void        clear_audio();
    static void callback(void *context, const dmr_burst_t *value);

    alignas(8) uint8_t phy_storage_[3608] {};
    dmr_phy_rx  *phy_ = nullptr;
    Frontend     frontend_;
    uint64_t     last_ = 0;
    bool         have_last_ = false;
    uint8_t      frames_[9][9] {};
    unsigned     head_ = 0, tail_ = 0, count_ = 0;
    uint32_t     generation_ = 0, decoder_generation_ = 0;
    bool         decoder_valid_ = false;
    bool         audio_enabled_ = true;
    RxSignalling signalling_ {};
};

// Device self-test: frontend PRNG + short real channelized IQ -> PCM.
// 0=OK, 1=cancelled, negative=failed. Shared instance avoids stack allocation.

// Reconstruct the one shared instance only while RX/decoder are quiescent.
Pipeline &fresh_pipeline();
int       iq_self_test(bool (*stop)());

}
