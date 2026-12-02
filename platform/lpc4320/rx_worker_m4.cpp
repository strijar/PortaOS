#include "rx_worker_m4.hpp"
#include "rx_dma_m4.hpp"
#include "sgpio_m4.hpp"
#include "interrupts.hpp"
#include "platform.hpp"
#include "core_link.hpp"

namespace portaos {

namespace {

RxWorker worker;
void    *cookie;
uint32_t previous_priority;

bool thread() noexcept {
    uint32_t ipsr;

    asm volatile("mrs %0, ipsr" : "=r"(ipsr));
    return ipsr == 0;
}

}

bool rx_worker_idle() noexcept {
    return !worker && !(reg(0xe000ed04) & ((1u << 28) | 0x1ffu));
}

bool rx_set_worker(RxWorker next, void *context) noexcept {
    if (!thread())
        return false;

    InterruptGuard guard;

    if (!next || worker || !rx_dma_idle() || !sgpio_idle() ||
        (reg(0xe000ed04) & (1u << 28)))
        return false;

    previous_priority = reg(0xe000ed20) & (0xffu << 16);
    // DMA IRQ 0x40 preempts RX 0x80; IRQ1/SysTick have lower urgency.
    reg(0xe000ed20) = (reg(0xe000ed20) & ~(0xffu << 16)) | (0x80u << 16);
    cookie = context;
    worker = next;
    asm volatile("dmb" ::: "memory");
    return true;
}

void rx_worker_notify() noexcept {
    if (worker)
        reg(0xe000ed04) = 1u << 28;
}

void rx_worker_clear() noexcept {
    InterruptGuard guard;

    if (worker) {
        worker = nullptr;
        cookie = nullptr;
        reg(0xe000ed20) = (reg(0xe000ed20) & ~(0xffu << 16)) | previous_priority;
    }

    reg(0xe000ed04) = 1u << 27;
    asm volatile("dsb\n isb" ::: "memory");
}

void rx_worker_run() noexcept {
    // A single core cannot execute Thread Stop while this handler is active.
    // IRQ2 may pend another pass, but PendSV cannot reenter itself.
    if (worker) {
        auto          &link = core_link();
        const uint32_t blocks = link.frames;
        const uint32_t begin = reg(0x40084008);

        worker(cookie);

        const uint32_t elapsed = reg(0x40084008) - begin;
        const uint32_t count = link.frames - blocks;

        // DMR publishes only fully processed blocks. Include IRQ preemption
        // and copying; for a multi-block callback this is its per-block mean.
        if (count && count <= 3) {
            const uint32_t us = elapsed / (200u * count);

            if (us > link.rx_metrics[0])
                link.rx_metrics[0] = us;
        }
    }
}

}

extern "C" void PendSV_Handler() noexcept {
    portaos::rx_worker_run();
}
