#include "dispatch_m4.hpp"
#include "rx_worker_m4.hpp"
#include "platform.hpp"

extern "C" int32_t portaos_app_call(uint32_t, uint32_t, const portaos::DspContext *) noexcept;

// This notification handler never invokes application pointers. M0 TXEV is
// external IRQ1; acknowledge its latch (Mayhem LPC43xx CREG M0APPTXEVENT).

extern "C" void M0APP_IRQHandler() noexcept {
    portaos::reg(0x40043400) = 0;
    asm volatile("dsb" ::: "memory");
}

// During audio polling, also wake RX so a stalled source cannot hide forever.

extern "C" void SysTick_Handler() noexcept {
    portaos::rx_worker_notify();
}

namespace portaos {

int32_t dsp_call(uint32_t entry, uint32_t stack, const DspContext *context) noexcept {
    asm volatile("cpsie i\n isb" ::: "memory");

    const int32_t result = portaos_app_call(entry, stack, context);

    asm volatile("cpsid i\n dsb\n isb" ::: "memory");
    return result;
}

}
