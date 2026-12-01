#pragma once

#include <cstdint>

// DEBUG-boot-stage: temporary physical LED observation, independent of LCD,
// timers and initialized RAM. Remove after the failing startup stage is found.
extern "C" void portaos_boot_trace(uint32_t stage) noexcept;

extern "C" [[noreturn]] void portaos_boot_error(uint32_t pulses) noexcept;
