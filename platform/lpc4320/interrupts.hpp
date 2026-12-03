#pragma once

#include <cstdint>

namespace portaos {

// Save/restore permits use inside SysTick and nested bus transactions.

class InterruptGuard {
  public:
    InterruptGuard() noexcept {
        asm volatile("mrs %0, primask\n cpsid i" : "=r"(saved_)::"memory");
    }

    ~InterruptGuard() noexcept {
        asm volatile("msr primask, %0" ::"r"(saved_) : "memory");
    }

    InterruptGuard(const InterruptGuard &) = delete;
    InterruptGuard &operator=(const InterruptGuard &) = delete;

  private:
    uint32_t saved_;
};

}
