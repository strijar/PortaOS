/* RX DMA layout derived from local Mayhem fd78b3b159f108d866931038dfdb2c6832ea447f,
 * baseband_dma.cpp, dmr/rx_thread.cpp and rx_dma_backlog.hpp.
 * Copyright (C) 2014 Jared Boone, ShareBrained Technology, Inc.
 * Copyright (C) 2026 Belousov Oleg aka R1CBU
 * GPL-2.0-or-later; see licenses/GPL-2.0.txt.
 */

#include "rx_dma_m4.hpp"
#include "audio_m4.hpp"
#include "rx_worker_m4.hpp"
#include "dma_m4.hpp"
#include "core_link.hpp"
#include "interrupts.hpp"
#include "platform.hpp"

extern "C" void portaos_rx_copy(uint32_t *destination, const volatile uint32_t *source) noexcept;

namespace portaos {

static_assert(RxDmaBlockWords == 1024, "Assembly snapshot copy requires 4096 bytes");

namespace {

constexpr uintptr_t dma_base = 0x40002000, channel = dma_base + 0x100;

#ifdef PORTAOS_ORACLE_RX
constexpr uintptr_t memory_begin = 0x20010000;
#else
constexpr uintptr_t memory_begin = 0x10080000;
#endif

constexpr uintptr_t memory_end = memory_begin + 0x8000;
constexpr uint32_t  ring_bytes = RxDmaBlockWords * 4 * 4;

// Four blocks at 2457600 IQ8 pairs/s, 200 MHz. The observed active block
// may already be near its end: after THREE block periods the same LLI can
// reappear. Reject that service gap rather than guessing a full ring lap.

constexpr uint32_t lap_ticks = 3u * (200000000u / 1200u);

// Figure 12 of UM10503 connects SGPIO to DMA master 0 only.

constexpr uint32_t control = 1024 | (2u << 18) | (2u << 21) | (1u << 25) | (1u << 27) | (1u << 31);
constexpr uint32_t configuration = (2u << 11) | (1u << 14) | (1u << 15);

struct Descriptor {
    uint32_t source, destination, next, control;
};

static_assert(sizeof(Descriptor) == 16 && alignof(Descriptor) >= 4, "GPDMA LLI layout");

Descriptor descriptors[4];
uint32_t  *ring;
uint32_t   produced, consumed, missed, newest, last_tick, previous_mux, previous_priority;
int32_t    fault;
bool       owned;
uint32_t   processing_begin;
bool       processing_pending;

bool memory(uintptr_t address, uint32_t bytes) noexcept {
    return !(address & 3) && address >= memory_begin && address <= memory_end - bytes;
}

uint32_t ticks() noexcept {
    return reg(0x40084008);
}

int active() noexcept {
    const uint32_t  next = reg(channel + 8);
    const uintptr_t base = reinterpret_cast<uintptr_t>(descriptors);

    if (next < base || next >= base + sizeof(descriptors) || ((next - base) & 15))
        return -1;

    return ((next - base) / sizeof(Descriptor) + 3) & 3;
}

// Before enabling the RF stream, separate RAM/bus access from SGPIO requests.
// Both finite transfers use the live RX masters and its destination bank.
// Failure retains ownership; only rx_dma_stop may release this buffer.

int32_t probe(uint32_t *buffer, bool from_sgpio) noexcept {
    uint32_t saved[4];

    for (unsigned i = 0; i < 4; ++i)
        saved[i] = buffer[i];

    if (!from_sgpio)
        for (unsigned i = 0; i < 4; ++i)
            buffer[i] = ~buffer[i + 4]; // Detect a missing write even in a zeroed ring.

    reg(dma_base + 8) = 1;
    reg(dma_base + 0x10) = 1;
    reg(channel) = from_sgpio ? 0x40101100 : reinterpret_cast<uintptr_t>(buffer + 4);
    reg(channel + 4) = reinterpret_cast<uintptr_t>(buffer);
    reg(channel + 8) = 0; // No LLI fetch and no peripheral request in either probe.
    reg(channel + 12) = (control & ~0xfffu) | 4 | (from_sgpio ? 0 : (1u << 26));
    asm volatile("dsb" ::: "memory");
    reg(channel + 16) = 1; // Memory-to-memory, DMA-controlled, no IRQ enabled.

    const uint32_t begin = ticks();
    const int32_t  error = from_sgpio ? -12 : -11;

    for (;;) {
        if (reg(dma_base + 0x18) & 1)
            return error;

        if ((reg(dma_base + 0x14) & 1) &&
            !(reg(channel + 16) & ((1u << 17) | 1)) && !(reg(dma_base + 0x1c) & 1))
            break;

        if (ticks() - begin > 200 * 1000)
            return error;
    }

    asm volatile("dmb" ::: "memory");

    bool matches = true;

    for (unsigned i = 0; i < 4; ++i) {
        if (!from_sgpio && buffer[i] != buffer[i + 4])
            matches = false;

        buffer[i] = saved[i];
    }

    return matches ? 0 : error;
}

void fail(int32_t error) noexcept {
    fault = error;

    // No wait in IRQ. Keep ownership until foreground stop proves quiescence.

    reg(channel + 16) = (reg(channel + 16) & ~((1u << 14) | (1u << 15))) | (1u << 18);
}

// Caller serializes against DMA IRQ. No PCM/decoder or application callback.

void service() noexcept {
    if (!owned || fault)
        return;

    const uint32_t error = reg(dma_base + 0x18) & 1;
    const uint32_t complete = reg(dma_base + 0x14) & 1;
    const uint32_t now = ticks();

    if (error) {
        reg(dma_base + 0x10) = 1;
        fail(-2);
    } else if (now - last_tick >= lap_ticks) {
        fail(-3); // Includes a stalled source; restart must re-establish continuity.
    } else if (complete) {
        // Clear first. A completion during accounting stays pending for the
        // next service; LLI still permits coalesced adjacent completions.

        reg(dma_base + 8) = 1;

        const int writing = active();

        if (writing < 0) {
            fail(-4);
        } else {
            const uint32_t index = (writing + 3) & 3;
            const uint32_t advance = (index - newest) & 3;

            // Same index after clearing TC can be a new lap or an IRQ whose
            // LLI advance was already observed. Discard rather than guess.

            if (!advance)
                fail(-3);
            else {
                produced += advance;
                newest = index;
                last_tick = now;
            }
        }
    }
}

}

bool rx_dma_idle() noexcept {
    return !owned;
}

int32_t rx_dma_start(uint32_t *buffer) noexcept {
    const uintptr_t address = reinterpret_cast<uintptr_t>(buffer);
    InterruptGuard  guard;

    if (owned || !memory(address, ring_bytes) || !dma::ready() ||
        (reg(dma_base + 0x1c) & 1) || (reg(channel + 16) & ((1u << 17) | 1)) ||
        (reg(0xe000e100) & 4))
        return -1;

    previous_priority = reg(0xe000e400) & (0xffu << 16);
    previous_mux = reg(0x4004311c) & 3;
    reg(0x4004311c) = (reg(0x4004311c) & ~3u) | 2; // Request 0 = SGPIO14.

    for (unsigned i = 0; i < 4; ++i)
        descriptors[i] = { 0x40101100, address + i * RxDmaBlockWords * 4, reinterpret_cast<uintptr_t>(&descriptors[(i + 1) & 3]), control };

    for (auto &value : core_link().rx_metrics)
        value = 0;

    ring = buffer;
    produced = consumed = missed = 0;
    processing_pending = false;
    newest = 3;
    fault = 0;
    last_tick = ticks();
    owned = true;
    fault = probe(buffer, false);

    if (!fault)
        fault = probe(buffer, true);

    if (fault)
        return fault;

    last_tick = ticks(); // Probe time is not part of live capture accounting.
    reg(dma_base + 8) = 1;
    reg(dma_base + 0x10) = 1;
    reg(channel) = descriptors[0].source;
    reg(channel + 4) = descriptors[0].destination;
    reg(channel + 8) = descriptors[0].next;
    reg(channel + 12) = control;
    reg(channel + 16) = configuration;
    reg(0xe000e280) = 4;

    // DMA IRQ2 is above default-priority SysTick/IRQ1 only after the latter
    // are assigned lower urgency at resident boot. No app ISR is installed.

    reg(0xe000e400) = (reg(0xe000e400) & ~(0xffu << 16)) | (0x40u << 16);
    reg(0xe000e100) = 4;
    asm volatile("dsb" ::: "memory");
    reg(channel + 16) = configuration | 1;
    return 0;
}

int32_t rx_dma_copy(uint32_t *snapshot, RxDmaStatus *status) noexcept {
    processing_pending = false;

    const uintptr_t destination = reinterpret_cast<uintptr_t>(snapshot);
    uint32_t        sequence, index, begin;

    if (!status || !memory(destination, RxDmaBlockWords * 4))
        return -1;

    {
        InterruptGuard  guard;
        const uintptr_t source = reinterpret_cast<uintptr_t>(ring);

        if (!owned || (destination < source + ring_bytes && destination + RxDmaBlockWords * 4 > source))
            return -1;

        service();
        *status = { produced, missed, fault };

        if (fault)
            return fault;

        uint32_t available = produced - consumed;

        if (!available)
            return 0;

        if (available > 3) {
            core_link().rx_metrics[2] += available - 3;
            missed += available - 3;
            consumed = produced - 3;
            available = 3;
        }

        sequence = ++consumed;
        index = (newest - (available - 1)) & 3;
        begin = ticks();

        const int writing = active();

        if (writing < 0)
            fail(-4);

        if (fault || writing == int(index)) {
            ++core_link().rx_metrics[3];
            ++missed;
            *status = { produced, missed, fault };
            return fault ? fault : 0;
        }
    }

    const volatile uint32_t *source = ring + index * RxDmaBlockWords;

    portaos_rx_copy(snapshot, source);

    asm volatile("dmb" ::: "memory");
    InterruptGuard guard;

    service();

    const int writing = active();

    if (writing < 0 && !fault)
        fail(-4);

    const uint32_t elapsed = ticks() - begin;
    auto          &metrics = core_link().rx_metrics;

    if (elapsed / 200 > metrics[1])
        metrics[1] = elapsed / 200;

    const bool valid = !fault && writing >= 0 && writing != int(index) &&
                       produced - sequence < 3 && elapsed < lap_ticks;

    if (!valid) {
        ++metrics[3];
        ++missed;
    }

    if (valid) {
        processing_begin = begin;
        processing_pending = true;
    }

    *status = { produced, missed, fault };
    return fault ? fault : valid ? 1
                                 : 0;
}

void rx_dma_processed() noexcept {
    if (!processing_pending)
        return;

    processing_pending = false;

    const uint32_t us = (ticks() - processing_begin) / 200;
    auto          &maximum = core_link().rx_metrics[0];

    if (us > maximum)
        maximum = us;
}

int32_t rx_dma_stop() noexcept {
    processing_pending = false;

    {
        InterruptGuard guard;

        if (!owned)
            return 0;

        reg(0xe000e180) = 4;
        reg(channel + 16) = (reg(channel + 16) & ~((1u << 14) | (1u << 15))) | (1u << 18);
    }

    // Preserve RX diagnostics for a fault/failed halt, but a successful RX
    // stop must not overwrite the audio error which triggered shutdown.

    const uint32_t snapshot[] = { reg(channel + 12), reg(channel + 4), reg(channel + 8), reg(channel + 16) };
    auto          &link = core_link();

    if (fault)
        for (unsigned i = 0; i < 4; ++i)
            link.audio[i] = snapshot[i];

    const uint32_t begin = ticks();

    while (reg(channel + 16) & (1u << 17))
        if (ticks() - begin > 200 * 10000)
            break;

    // Like the audio stop path and Mayhem Channel::disable, clear ENABLE
    // even if HALT did not drain. Buffered RX samples are being discarded.

    reg(channel + 16) &= ~1u;
    asm volatile("dsb" ::: "memory");

    const uint32_t disable_begin = ticks();

    while ((reg(channel + 16) & ((1u << 17) | 1)) || (reg(dma_base + 0x1c) & 1))
        if (ticks() - disable_begin > 200 * 10000) {
            fault = -5;

            for (unsigned i = 0; i < 4; ++i)
                link.audio[i] = snapshot[i];

            return -5; // No proof of quiescence: retain ring/descriptors.
        }

    InterruptGuard guard;

    reg(channel) = reg(channel + 4) = reg(channel + 8) = reg(channel + 12) = 0;
    reg(channel + 16) = 0;
    reg(dma_base + 8) = 1;
    reg(dma_base + 0x10) = 1;
    reg(0xe000e280) = 4;
    reg(0x4004311c) = (reg(0x4004311c) & ~3u) | previous_mux;
    reg(0xe000e400) = (reg(0xe000e400) & ~(0xffu << 16)) | previous_priority;
    asm volatile("dsb" ::: "memory");
    ring = nullptr;
    owned = false;

    return 0;
}

}

extern "C" void DMA_IRQHandler() noexcept {
    portaos::audio_dma_irq();
    portaos::service();
    portaos::rx_worker_notify();
    asm volatile("dsb" ::: "memory");
}
