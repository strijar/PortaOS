#pragma once

#include <cstdint>

namespace portaos::max2837 {

// Internal M0 second-IF service, with RF bus owned; initialize only while M4 is parked.
// Initializes in standby. Neither return value proves PLL lock or RF reception.
// 0=OK; -(100+reg)=write, -(200+reg)=read, -(300+reg)=mismatch, -400=mode.

int32_t initialize() noexcept;

// LO 2.3..2.7 GHz; exact LNA 0..40/8 dB and VGA 0..62/2 dB; LPF 1.75 MHz.
// Leaves standby; caller enables RX only after the entire RF path is ready.

bool configure(uint32_t lo_hz, unsigned lna_db, unsigned vga_db) noexcept;
void invalidate() noexcept;

}
