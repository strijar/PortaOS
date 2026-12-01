#pragma once

#include "frontend.hpp"
#include "call_info.hpp"
#include "receiver.h"

namespace portaos::dmr {

// One burst of pending PCM, owned by M4. Consume before the next burst.
// init() must succeed before sample()/block(); reset clears pending PCM.
// The current vocoder has one global state: only one Pipeline may decode.

class Pipeline {
  public:
    bool init();
    void reset();
    void sample(IQ16 iq);
    IQ16 block(const IQ8 *input);
    void burst(const dmr_burst_t &value);
    void consume();

    CallInfo call;
    int16_t  pcm[480] {};
    bool     ready = false, overflow = false;
    unsigned decoded = 0;

  private:
    void        clear_audio();
    static void callback(void *context, const dmr_burst_t *value);

    alignas(8) uint8_t phy_storage_[3608] {};
    dmr_phy_rx *phy_ = nullptr;
    Frontend    frontend_;
    uint64_t    last_ = 0;
    bool        have_last_ = false;
};

// Device self-test: frontend PRNG + short real channelized IQ -> PCM.
// 0=OK, 1=cancelled, negative=failed. Shared instance avoids stack allocation.

int iq_self_test(bool (*stop)());

}
