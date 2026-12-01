#pragma once

#include <cstdint>

#ifndef PORTAOS_CORE_MHZ
#define PORTAOS_CORE_MHZ 12
#endif

namespace portaos {

constexpr uint32_t core_mhz = PORTAOS_CORE_MHZ;

static_assert(core_mhz == 12 || core_mhz == 96 || core_mhz == 200, "Recheck clock tree and LCD timing for new frequencies");

inline uint32_t cycle_count() noexcept {
#if PORTAOS_M0
    return *reinterpret_cast<volatile uint32_t *>(0x40084008);
#else
    return *reinterpret_cast<volatile uint32_t *>(0xe0001004);
#endif
}

#if PORTAOS_MEMORY_DIAGNOSTICS
void     stack_paint(uint32_t *begin, uint32_t *end) noexcept;
uint32_t stack_used(const uint32_t *begin, const uint32_t *end) noexcept;
uint32_t heap_peak_bytes() noexcept;
uint32_t stack_used_bytes() noexcept;
#endif

bool cycle_counter_start() noexcept;
bool m4_ping(uint32_t token) noexcept;

volatile uint32_t &reg(uintptr_t address) noexcept;
bool               platform_init() noexcept;
void               delay_us(uint32_t us) noexcept;
void               delay_ms(uint32_t ms) noexcept;
[[noreturn]] void  stop(uint32_t status) noexcept;

}

extern "C" volatile uint32_t portaos_status;
