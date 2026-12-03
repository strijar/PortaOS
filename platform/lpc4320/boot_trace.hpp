#pragma once

#include <cstdint>

// Fatal LED indication for boards without a debugger; normal boot is silent.

extern "C" [[noreturn]] void portaos_boot_error(uint32_t pulses) noexcept;
extern "C" void portaos_leds_off() noexcept;
