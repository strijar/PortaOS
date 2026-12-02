// Actual resident RX driver and NVIC IRQ2; LPC4320 registers are modeled.
#include "platform/lpc4320/rx_dma_m4.hpp"
#include "platform/lpc4320/rx_worker_m4.hpp"
#include "platform/lpc4320/sgpio_m4.hpp"
#include "platform/lpc4320/dma_m4.hpp"
#include "platform/lpc4320/platform.hpp"
#include "platform/lpc4320/core_link.hpp"
#include <cstdint>

extern "C" {
#include "gpio.h"
#include "gpio_lpc.h"

volatile uint32_t *portaos_oracle_mmio(uintptr_t address) {
    return &portaos::reg(address);
}

// GPIO MMIO only is modeled; SGPIO configuration executes upstream sgpio.c.
void gpio_write(gpio_t gpio, bool value) {
    portaos::reg(reinterpret_cast<uintptr_t>(gpio->gpio_w)) = value;
}
}

namespace {

struct Cell {
    uintptr_t address;
    uint32_t  value;
} cells[192];
unsigned  used, irq_count, copy_reads, copy_advance;
uint32_t  now, tick_step = 100, previous_sgpio_output;
uintptr_t first_lli;
unsigned  probe_failure;
uint32_t  capture_events = 0x81;
bool      probe_stuck;
bool      sgpio_model, clock_failure, reset_failure, stuck_slices, abort_clears_active, drain_needs_capture;

uint32_t &cell(uintptr_t address) {
    for (unsigned i = 0; i < used; ++i)
        if (cells[i].address == address)
            return cells[i].value;

    cells[used] = { address, 0 };
    return cells[used++].value;
}

[[noreturn]] void quit(unsigned code) {
    const uint32_t       args[] = { 0x20026, code };
    register unsigned    r0 asm("r0") = 0x20;
    register const void *r1 asm("r1") = args;

    asm volatile("bkpt 0xab" : "+r"(r0), "+r"(r1)::"memory");
    for (;;) {
    }
}

void require(bool ok, unsigned code) {
    if (!ok)
        quit(code);
}

void advance(unsigned count) {
    for (unsigned i = 0; i < count; ++i) {
        const auto *next = reinterpret_cast<const uint32_t *>(cell(0x40002108));

        cell(0x40002104) = next[1];
        cell(0x40002108) = next[2];
    }

    cell(0x40002014) |= 1;
    now += count * 160000;
}

void interrupt() {
    const unsigned before = irq_count;

    *reinterpret_cast<volatile uint32_t *>(0xe000e200) = 4;
    asm volatile("dsb\n isb" ::: "memory");
    require(irq_count > before, 21); // A deferred consumer may trigger a nested DMA IRQ.
}

void start() {
    require(portaos::rx_dma_start(reinterpret_cast<uint32_t *>(0x20010000)) == 0, 22);
    first_lli = cell(0x40002108) - 16;
}

void stop() {
    require(portaos::rx_dma_stop() == 0 && portaos::rx_dma_idle(), 23);
    require(!(*reinterpret_cast<volatile uint32_t *>(0xe000e100) & 4), 24);
    require(cell(0x4004311c) == 0x12345679, 25);
    require(cell(0x40002014) == 4 && cell(0x40002018) == 4, 26);
    require(cell(0x40002100) == 0 && cell(0x40002108) == 0, 27);
    require(cell(0x40002140) == 0x12345678 && cell(0x40002150) == 1, 28);
}

unsigned worker_calls, worker_depth;
bool     worker_nested;

void consume(void *cookie) noexcept {
    uint32_t             ipsr;
    portaos::RxDmaStatus status {};

    asm volatile("mrs %0, ipsr" : "=r"(ipsr));
    require(ipsr == 14 && ++worker_depth == 1, 86);
    require(!portaos::rx_set_worker(consume, cookie), 87);
    require(portaos::rx_stop() == -1, 88);
    require(portaos::rx_dma_copy(static_cast<uint32_t *>(cookie), &status) == 1, 89);
    ++worker_calls;
    asm volatile("vmov.f32 s0, #2.0" ::: "s0");

    if (worker_nested && worker_calls == 1) {
        advance(1);
        interrupt(); // DMA IRQ2 preempts PendSV and requests another pass.
        require(worker_calls == 1 && worker_depth == 1, 90);
    }

    --worker_depth;
    portaos::rx_dma_processed();
    ++portaos::core_link().frames; // DMR worker publishes processed block count.
}

}

namespace portaos {

volatile uint32_t &reg(uintptr_t address) noexcept {
    // W1C affects only the written bits. Keep channel 2's sticky status.
    cell(0x40002014) &= ~cell(0x40002008);
    cell(0x40002018) &= ~cell(0x40002010);
    cell(0x40002008) = cell(0x40002010) = 0;

    if (sgpio_model) {
        if (address == 0x4005171c && !clock_failure)
            cell(address) = cell(0x40051718) & 1;

        if (address == 0x40053154 && !reset_failure)
            cell(address) |= 1u << 25;

        if (address == 0x4010121c && stuck_slices)
            cell(address) = 0x89;

        if (address >= 0x40101000 && address < 0x40102000)
            require(cell(0x4005171c) & 1, 50);

        // Permit DISABLE, RX DIRECTION and the internal DMA request output.
        require(!(cell(0x40101218) & ~0x4c00u), 51);
        require(!(cell(0x40101214) & 0x800u), 52);

        // Capture without DMA is allowed only for the finite preflight probe
        // while RX DMA owns no memory. Live capture requires an armed channel.
        if ((previous_sgpio_output & 0x400) && !(cell(0x40101214) & 0x400) && cell(0x4010121c))
            require((cell(0x40002110) & 1) || portaos::rx_dma_idle(), 53);

        cell(0x40101f0c) &= ~cell(0x40101f10);
        cell(0x40101f2c) &= ~cell(0x40101f30);
        cell(0x40101f10) = cell(0x40101f30) = 0;

        if (address == 0x40101f2c && !(cell(0x40101214) & 0x400)) {
            cell(0x40101f0c) |= capture_events;
            cell(0x40101f2c) |= capture_events;
        }

        previous_sgpio_output = cell(0x40101214);
    }

    // Finite preflight transfers: model bus access independently of requests.
    if (cell(0x40002110) == 1 && cell(0x40002108) == 0) {
        const uint32_t source = cell(0x40002100);
        auto          *destination = reinterpret_cast<uint32_t *>(cell(0x40002104));

        require((cell(0x4000210c) & 0xfff) == 4, 121);

        if (probe_failure == (source == 0x40101100 ? 2u : 1u)) {
            cell(0x40002110) = probe_stuck ? (1u << 17) | 1 : 0;

            if (!probe_stuck)
                cell(0x40002018) |= 1;
        } else {
            for (unsigned i = 0; i < 4; ++i)
                destination[i] = source == 0x40101100 ? cell(source) : reinterpret_cast<const uint32_t *>(source)[i];

            cell(0x40002110) = 0;
            cell(0x4000210c) &= ~0xfffu;
            cell(0x40002014) |= 1;
        }
    }

    if (address >= 0xe0000000)
        return *reinterpret_cast<volatile uint32_t *>(address);

    if (drain_needs_capture && (cell(0x40002110) & (1u << 18)) &&
        cell(0x4010121c) == 0x89 && !(cell(0x40101214) & 0x400))
        cell(0x40002110) &= ~(1u << 17);

    if (abort_clears_active && !(cell(0x40002110) & 1))
        cell(0x40002110) &= ~(1u << 17);

    if (address == 0x4000201c)
        cell(address) = (cell(0x40002110) & 1) | ((cell(0x40002150) & 1) << 2);

    if (address == 0x40084008) {
        now += tick_step;
        return now;
    }

    // Advance hardware at the post-copy service boundary, before its IRQ.
    if (address == 0x40002018 && copy_advance && ++copy_reads == 2) {
        advance(copy_advance);
        copy_advance = 0;
    }

    return cell(address);
}

}

extern "C" void DMA_IRQHandler() noexcept;
extern "C" void Test_DMA_IRQHandler() {
    ++irq_count;
    DMA_IRQHandler();
}

extern "C" int main() {
    cell(0x40053150) = 0xffffffff;
    require(portaos::dma::initialize(), 1);
    cell(0x40002140) = 0x12345678;
    cell(0x40002150) = 1;
    cell(0x40002014) = cell(0x40002018) = 4;
    cell(0x4004311c) = 0x12345679;

    auto                *ring = reinterpret_cast<uint32_t *>(0x20010000);
    auto                *snapshot = ring + 4096;
    portaos::RxDmaStatus status {};

    for (unsigned i = 0; i < 4096; ++i)
        ring[i] = 0x12340000 + i;

    require(portaos::rx_dma_start(reinterpret_cast<uint32_t *>(0x20010001)) == -1, 2);
    require(portaos::rx_dma_start(ring + 4097) == -1, 3);
    cell(0x40002110) = 1u << 17;
    require(portaos::rx_dma_start(ring) == -1, 4);
    cell(0x40002110) = 0;
    start();
    require(portaos::rx_dma_start(ring) == -1, 5);
    require(cell(0x40002100) == 0x40101100 && cell(0x40002104) == 0x20010000, 6);
    const uint32_t control = cell(0x4000210c);

    require((control & 0xfff) == 1024 && ((control >> 12) & 63) == 0, 7);
    require(((control >> 18) & 63) == 18 && ((control >> 24) & 15) == 10, 8);
    require(portaos::rx_dma_copy(ring, &status) == -1, 9);
    require(portaos::rx_dma_copy(snapshot, &status) == 0, 10);

    advance(1);
    interrupt();
    require(portaos::rx_dma_copy(snapshot, &status) == 1, 11);
    require(status.completed == 1 && status.missed == 0, 12);
    for (unsigned i = 0; i < 1024; ++i)
        require(snapshot[i] == ring[i], 13);

    // Foreground DSP timing must work without a PendSV worker. Do not count
    // later idle time, repeated publication, or an unsuccessful snapshot.
    now += 200 * 300;
    portaos::rx_dma_processed();

    const uint32_t measured = portaos::core_link().rx_metrics[0];

    require(measured >= 300 && measured < 310, 143);
    now += 200 * 100;
    portaos::rx_dma_processed();
    require(portaos::core_link().rx_metrics[0] == measured, 144);
    require(portaos::rx_dma_copy(snapshot, &status) == 0, 145);
    portaos::rx_dma_processed();
    require(portaos::core_link().rx_metrics[0] == measured, 146);

    // Coalesced completions, sustained wrap and ordering while channel 2 runs.
    advance(2);
    interrupt();
    for (unsigned block = 1; block <= 2; ++block) {
        require(portaos::rx_dma_copy(snapshot, &status) == 1, 14);
        require(snapshot[0] == ring[block * 1024], 15);
    }
    for (unsigned block = 3; block < 19; ++block) {
        advance(1);
        interrupt();
        require(portaos::rx_dma_copy(snapshot, &status) == 1, 16);
        require(snapshot[1023] == ring[(block & 3) * 1024 + 1023], 17);
    }
    stop();

    start();
    for (unsigned i = 0; i < 5; ++i) {
        advance(1);
        interrupt();
    }
    require(portaos::rx_dma_copy(snapshot, &status) == 1, 30);
    require(status.completed == 5 && status.missed == 2 && snapshot[0] == ring[2048], 31);
    require(portaos::core_link().rx_metrics[2] == 2 && portaos::core_link().rx_metrics[3] == 0, 138);
    stop();

    // A normal RX shutdown must retain the preceding audio underrun snapshot.
    start();

    for (unsigned i = 0; i < 4; ++i)
        portaos::core_link().audio[i] = 0xa5030102u + i;

    stop();

    for (unsigned i = 0; i < 4; ++i)
        require(portaos::core_link().audio[i] == 0xa5030102u + i, 142);

    // During copy, DMA reaches the source; never publish that snapshot.
    start();
    advance(1);
    interrupt();
    copy_reads = 0;
    copy_advance = 3;
    require(portaos::rx_dma_copy(snapshot, &status) == 0, 32);
    require(status.missed == 1 && status.completed == 4, 33);
    require(portaos::core_link().rx_metrics[2] == 0 && portaos::core_link().rx_metrics[3] == 1, 139);
    require(portaos::core_link().rx_metrics[1] >= 2400, 140);
    stop();

    // Full lap, or missing/stalled IRQ service, is ambiguous: explicit fault.
    start();
    advance(4);
    interrupt();
    require(portaos::rx_dma_copy(snapshot, &status) == -3, 34);
    require(!portaos::rx_dma_idle(), 35);
    stop();

    start();
    now += 500000;
    require(portaos::rx_dma_copy(snapshot, &status) == -3, 36);
    stop();

    start();
    cell(0x40002018) |= 1;
    interrupt();
    require(portaos::rx_dma_copy(snapshot, &status) == -2, 37);
    stop();

    start();
    cell(0x40002108) = first_lli + 1;
    cell(0x40002014) |= 1;
    interrupt();
    require(portaos::rx_dma_copy(snapshot, &status) == -4, 38);
    stop();

    // Polling may consume a completion before the pending IRQ dispatches.
    start();
    advance(1);
    require(portaos::rx_dma_copy(snapshot, &status) == 1, 42);
    interrupt();
    require(portaos::rx_dma_copy(snapshot, &status) == 0 && !status.error, 43);
    stop();

    now = 0xffff0000;
    start();
    advance(1);
    interrupt();
    require(portaos::rx_dma_copy(snapshot, &status) == 1, 44);
    stop();

    // HALT can fail to drain, but clearing ENABLE still aborts the channel.
    // This must reach disable, then prove ACTIVE/ENABLE/ENBLDCHNS are clear.
    start();
    cell(0x40002110) |= 1u << 17;
    abort_clears_active = true;
    tick_step = 200000;
    stop();
    abort_clears_active = false;
    tick_step = 100;

    // Stuck ACTIVE keeps the borrowed ring and forbids park/restart.
    start();
    cell(0x40002110) |= 1u << 17;
    tick_step = 200000;
    require(portaos::rx_dma_stop() == -5 && !portaos::rx_dma_idle(), 39);
    require(portaos::rx_dma_start(ring) == -1, 40);
    require(portaos::rx_dma_copy(snapshot, &status) == -5, 45);
    require(cell(0x40002100) == 0x40101100, 41);
    cell(0x40002110) &= ~(1u << 17);
    tick_step = 100;
    stop();
    start();
    stop();
    // High-level Start/Stop: no SGPIO activity before valid clock/reset.
    sgpio_model = true;
    cell(0x4005006c) = 0x01000000;
    require(portaos::rx_start(ring) == -7, 115);
    cell(0x4005006c) = 0x0e000000;
    cell(0x40050064) = 1;
    clock_failure = true;
    require(portaos::rx_start(ring) == -8, 54);
    require(cell(0x400860b8) == 0 && portaos::sgpio_idle(), 55);
    clock_failure = false;
    reset_failure = true;
    require(portaos::rx_start(ring) == -9, 56);
    reset_failure = false;
    // Inherited enabled peripheral base on PLL1, but no running capture.
    // This is a valid starting state, not a clock-source conflict.
    cell(0x40050064) = 0x09000800;
    cell(0x40051004) = 1u << 6;
    // Prior firmware may have driven HOST_SYNC_EN high. Preserve other GPIO5
    // directions and M0's Q_INVERT while establishing free-running capture.
    cell(0x400f6014) = 0xffffffff;
    cell(0x40086220) = 0;
    cell(0x400860c8) = 0x10;
    cell(0x400f5034) = 1;
    require(portaos::rx_start(ring) == 0, 57);
    require(cell(0x40050064) == 0x0e000800, 116);
    require(cell(0x400f6294) == (1u << 12), 83);
    require(cell(0x400f6014) == (0xffffffffu & ~(1u << 12)), 84);
    require(cell(0x40086220) == 0x1f && cell(0x400860c8) == 0x10, 85);
    require(cell(0x400f5034) == 1, 120); // Preserve M0 mixer inversion.
    require(!portaos::sgpio_idle() && !portaos::rx_dma_idle(), 58);
    require(cell(0x40101040) == 0xe1 && cell(0x4010105c) == 0x8e1, 59);
    require(cell(0x40101080) == 0xc4 && cell(0x4010109c) == 4, 60);
    require(cell(0x401011c0) == 0x303 && cell(0x401011dc) == 0x1f1f, 61);
    require(cell(0x401010dc) == 0x11111111 && cell(0x4010111c) == 0x11111111, 62);
    require(cell(0x4010121c) == 0x89 && cell(0x40101218) == 0x4c00, 63);
    require(cell(0x400860b8) == 0xf6 && cell(0x40086498) == 0xf6, 64);
    require(cell(0x4008630c) == 0xf2 && cell(0x40086108) == 0xf0, 65);
    require(portaos::rx_start(ring) == -1, 66);
    require(portaos::rx_stop() == 0, 67);
    require(portaos::sgpio_idle() && portaos::rx_dma_idle(), 68);
    require(cell(0x4010121c) == 0 && cell(0x40101214) == 0x400, 69);
    require(portaos::rx_start(reinterpret_cast<uint32_t *>(0x20010001)) == -1, 70);
    require(portaos::sgpio_idle() && portaos::rx_dma_idle(), 71);

    require(portaos::rx_start(ring) == 0, 72);
    cell(0x40002110) |= 1u << 17;
    drain_needs_capture = true;
    require(portaos::rx_stop() == 0, 117);
    require(cell(0x4010121c) == 0 && cell(0x40101214) == 0x400, 118);
    drain_needs_capture = false;

    require(portaos::rx_start(ring) == 0, 119);
    cell(0x40002110) |= 1u << 17;
    tick_step = 200000;
    require(portaos::rx_stop() == -5, 73);
    require(!portaos::sgpio_idle() && !portaos::rx_dma_idle(), 74);
    require(cell(0x4010121c) == 0x89 && cell(0x40101214) == 0, 75);
    cell(0x40002110) &= ~(1u << 17);
    tick_step = 100;
    require(portaos::rx_stop() == 0, 76);
    require(portaos::sgpio_idle() && portaos::rx_dma_idle(), 77);
    require(portaos::rx_start(ring) == 0, 80);
    stuck_slices = true;
    require(portaos::rx_stop() == -6 && !portaos::sgpio_idle(), 81);
    stuck_slices = false;
    require(portaos::rx_stop() == 0 && portaos::sgpio_idle(), 82);
    cell(0x4010121c) = 0x89;
    require(portaos::rx_start(ring) == -1 && cell(0x4010121c) == 0x89, 78);
    cell(0x4010121c) = 0;
    require(portaos::rx_stop() == 0, 79);
    const uint32_t previous_priority = portaos::reg(0xe000ed20);

    require(portaos::rx_set_worker(consume, snapshot), 91);
    require(!portaos::rx_set_worker(consume, snapshot), 92);
    require(!portaos::rx_worker_idle(), 93);
    require(portaos::rx_start(ring) == 0, 94);
    worker_nested = true;
    advance(1);
    asm volatile("vmov.f32 s0, #1.0" ::: "s0");
    interrupt();

    uint32_t fp;

    asm volatile("vmov %0, s0" : "=r"(fp));
    require(worker_calls == 2 && !worker_depth && fp == 0x3f800000, 95);
    require(portaos::core_link().rx_metrics[0] >= 800, 141);
    require(portaos::rx_stop() == 0 && portaos::rx_worker_idle(), 96);
    require(portaos::reg(0xe000ed20) == previous_priority, 97);

    // Stop removes a callback even when its PendSV has not run yet.
    require(portaos::rx_set_worker(consume, snapshot), 98);
    require(portaos::rx_start(ring) == 0, 99);
    for (auto value : portaos::core_link().rx_metrics)
        require(value == 0, 142);
    asm volatile("cpsid i" ::: "memory");
    portaos::rx_worker_notify();
    require(portaos::rx_stop() == 0 && portaos::rx_worker_idle(), 100);
    asm volatile("cpsie i\n isb" ::: "memory");
    require(worker_calls == 2, 101);

    // Invalid Start releases a pre-registered callback too.
    require(portaos::rx_set_worker(consume, snapshot), 102);
    require(portaos::rx_start(reinterpret_cast<uint32_t *>(0x20010001)) == -1, 103);
    require(portaos::rx_worker_idle(), 104);

    require(portaos::rx_set_worker(consume, snapshot), 105);
    require(portaos::rx_start(ring) == 0, 106);
    cell(0x40002110) |= 1u << 17;
    tick_step = 200000;
    require(portaos::rx_stop() == -5 && portaos::rx_worker_idle(), 107);
    require(!portaos::rx_dma_idle() && !portaos::sgpio_idle(), 108);
    cell(0x40002110) &= ~(1u << 17);
    tick_step = 100;
    require(portaos::rx_stop() == 0, 109);
    for (probe_failure = 1; probe_failure <= 2; ++probe_failure) {
        require(portaos::rx_start(ring) == -10 - int(probe_failure), 122);
        require(!portaos::rx_dma_idle() && !portaos::sgpio_idle(), 123);
        require(cell(0x40101214) == 0x400 && cell(0x40002108) == 0, 124);
        require(portaos::rx_stop() == 0, 125);
    }

    probe_failure = 2;
    probe_stuck = true;
    tick_step = 200000;
    require(portaos::rx_start(ring) == -12, 126);
    require(portaos::rx_stop() == -5, 127);
    require(!portaos::rx_dma_idle() && !portaos::sgpio_idle(), 128);
    require(cell(0x4010121c) == 0x89, 129);
    cell(0x40002110) = 0;
    probe_failure = 0;
    probe_stuck = false;
    tick_step = 100;
    require(portaos::rx_stop() == 0, 130);
    require(portaos::rx_start(ring) == 0 && portaos::rx_stop() == 0, 131);
    capture_events = 0;
    cell(0x40101f2c) = 0x81; // Stale status must not pass the capture probe.
    require(portaos::rx_start(ring) == -13, 132);
    require(portaos::rx_dma_idle() && portaos::sgpio_idle(), 133);
    require(cell(0x40101214) == 0x400 && cell(0x4010121c) == 0, 134);
    capture_events = 1; // Data slice runs, but DMA request slice H does not.
    require(portaos::rx_start(ring) == -13, 135);
    require(portaos::rx_stop() == 0, 136);
    capture_events = 0x81;
    require(portaos::rx_start(ring) == 0 && portaos::rx_stop() == 0, 137);
    quit(0);
}

namespace portaos {

// This oracle isolates RX; actual audio IRQ handling is tested by audio_hw.cpp.
void audio_dma_irq() noexcept {
}

}
