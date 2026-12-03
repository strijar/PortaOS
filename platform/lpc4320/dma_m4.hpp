#pragma once

namespace portaos::dma {

// Resident M4 owns the controller for the whole boot. Initialize before M0
// starts; TIMER0 must already run at 200 MHz. Never call from an ISR.

bool initialize() noexcept;
bool ready() noexcept;

// Park/unload requires every channel to be disabled and no transfer active.

bool idle() noexcept;

}
