#pragma once

#include "boards/h4m/controls.hpp"
#include "input/keyboard_input.hpp"

namespace portaos {

class ControlsKeyboard : public lacon::KeyboardInput {
  public:
    explicit ControlsKeyboard(lacon::Group &group) noexcept
        : KeyboardInput(group) {
    }

    void reset() noexcept {
        cancel();
        down_ = 0;
        active_ = 5;
    }

    bool feed(controls::Event event) noexcept {
        constexpr lacon::Key keys[] = { lacon::Key::Right, lacon::Key::Left, lacon::Key::Down, lacon::Key::Up, lacon::Key::Enter };

        if (event.button == 5) {
            if (down_)
                return true; // Preserve a held Select; no chord/rotate shortcuts yet.

            const uint32_t key = uint32_t(event.value > 0 ? lacon::Key::Next : lacon::Key::Previous);

            return submit(key, true) && submit(key, false);
        }

        if (event.button >= 5)
            return false;

        const uint8_t mask = 1u << event.button;

        if (event.value) {
            down_ |= mask;

            if (active_ != 5)
                return true;

            active_ = event.button;
            return submit(uint32_t(keys[active_]), true);
        }

        down_ &= ~mask;

        if (active_ != event.button)
            return true;

        active_ = 5;
        return submit(uint32_t(keys[event.button]), false);
    }

  private:
    uint8_t down_ = 0;
    uint8_t active_ = 5;
};

}
