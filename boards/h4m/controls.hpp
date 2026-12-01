#pragma once

#include <cstdint>

namespace portaos::controls {

// CPLD bits 0..4: Right, Left, Down, Up, Select. Bits 5..6: encoder A/B.

struct Event {
    uint8_t button; // 0..4, or 5 for encoder.
    int8_t  value;  // Button down=1/up=0; encoder direction +1/-1.
};

// Pure sampled-input state machine. Caller serializes sample/pop/overflow.

class Decoder {
  public:
    void seed(uint8_t raw) noexcept;
    void discard(uint8_t raw) noexcept; // Drop queued transitions; held buttons require release.
    void sample(uint8_t raw) noexcept;  // Exactly one call per 1 ms sample.
    bool pop(Event &event) noexcept;

    bool overflow() const noexcept {
        return overflow_;
    }

  private:
    void    push(Event event) noexcept;

    Event   queue_[64] {};
    uint8_t head_ = 0;
    uint8_t tail_ = 0;
    uint8_t stable_ = 0;
    uint8_t debounce_[5] {};
    uint8_t phase_ = 0;
    int8_t  quarters_ = 0;
    bool    overflow_ = false;
};

void start() noexcept;
void discard() noexcept;
bool poll(Event &event) noexcept;
bool overflow() noexcept;

}
