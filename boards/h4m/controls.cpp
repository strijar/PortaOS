#include "controls.hpp"

namespace portaos::controls {

void Decoder::seed(uint8_t raw) noexcept {
    *this = Decoder {};
    phase_ = (raw >> 5) & 3;
}

void Decoder::discard(uint8_t raw) noexcept {
    seed(raw);
    stable_ = raw & 31;
}

void Decoder::push(Event event) noexcept {
    const uint8_t next = (head_ + 1) % 64;

    if (next == tail_) {
        overflow_ = true;
        return;
    }

    queue_[head_] = event;
    head_ = next;
}

bool Decoder::pop(Event &event) noexcept {
    if (head_ == tail_)
        return false;

    event = queue_[tail_];
    tail_ = (tail_ + 1) % 64;
    return true;
}

void Decoder::sample(uint8_t raw) noexcept {
    for (uint8_t button = 0; button < 5; ++button) {
        const uint8_t mask = 1u << button;

        if ((raw ^ stable_) & mask) {
            if (++debounce_[button] == 10) {
                stable_ ^= mask;
                debounce_[button] = 0;
                push({ button, int8_t((stable_ & mask) != 0) });
            }
        } else {
            debounce_[button] = 0;
        }
    }

    const uint8_t phase = (raw >> 5) & 3;
    const uint8_t changed = phase ^ phase_;

    if (changed == 3) {
        // Both bits changed: missed/invalid transition; discard partial turn.

        quarters_ = 0;
    } else if (changed != 0) {
        // Gray cycle 00 -> 01 -> 11 -> 10 -> 00, Mayhem's normal direction.

        const bool forward = (phase & 1) != ((phase_ >> 1) & 1);

        quarters_ += forward ? 1 : -1;

        // Owner measured two detents per full Gray cycle on this H4M.

        if (quarters_ == 2 || quarters_ == -2) {
            push({ 5, int8_t(quarters_ / 2) });
            quarters_ = 0;
        }
    }

    phase_ = phase;
}

}
