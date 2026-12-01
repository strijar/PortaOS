#pragma once

#include <cstdint>

namespace portaos::app {

// ABI 1: privileged M4, AAPCS hard-float, one normal return on PSP.
// No kernel services, allocation ownership or C++ objects cross this boundary.

constexpr uint32_t Abi = 1, MinimumStack = 2048;

struct Context {
    uint32_t abi, size, stack_begin, stack_end;
};

static_assert(sizeof(Context) == 16);

// Caller is privileged Thread mode on MSP, after successful load/readback.
// App must preserve CONTROL, MSP, interrupt/clock/FPU configuration and VTOR.
// No callbacks or pointers into app RAM may survive return. Faults are fatal.

extern "C" int32_t portaos_app_call(uint32_t entry, uint32_t stack_top, const Context *context) noexcept;

}
