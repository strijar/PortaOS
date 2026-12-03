#pragma once

namespace portaos {

// Register may be volatile MMIO or a host peripheral model. Keep the actual
// START write sequence shared so tests can reproduce SI arriving between writes.

template <typename Register>

inline void i2c_start_condition(Register &set, Register &clear, bool repeated) noexcept {
    // Idle bus: clear stale SI before STA. Clearing SI after STA can consume
    // the new START-complete event (0x08) before the address has been supplied.

    if (!repeated)
        clear = 8;

    set = 32;

    // Held transfer: STA must be requested before releasing the current SI.

    if (repeated)
        clear = 8;
}

}
