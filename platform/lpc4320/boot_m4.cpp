/* Minimal pre-r6 HackRF boot. Si5351 settings derived from Mayhem
 * clock_manager.cpp and hw/si5351.*, fd78b3b159f108d866931038dfdb2c6832ea447f.
 * Copyright (C) 2014 Jared Boone, ShareBrained Technology, Inc.
 * GPL version 2 or (at your option) any later version, WITHOUT ANY WARRANTY.
 * See licenses/GPL-2.0.txt. Register addresses: local libopencm3 LPC43xx headers.
 */

#include "platform.hpp"
#include "core_link.hpp"
#include "audio_m4.hpp"
#include "dma_m4.hpp"
#include "dispatch_m4.hpp"
#include "rx_dma_m4.hpp"
#include "rx_worker_m4.hpp"
#include "sgpio_m4.hpp"
#include "boot_trace.hpp"
#include "i2c_start.hpp"
#include "system/dsp_abi.hpp"

extern "C" {
volatile uint32_t portaos_status;
bool              portaos_clock_200() noexcept;
}

extern "C" const uint8_t __kernel_build_id[];

namespace portaos {

volatile uint32_t &reg(uintptr_t address) noexcept {
    return *reinterpret_cast<volatile uint32_t *>(address);
}
}

namespace {

using portaos::reg;
constexpr uintptr_t i2c = 0x400a1000;

void wait_us(uint32_t us) {
    const uint32_t start = reg(0xe0001004);

    while (reg(0xe0001004) - start < us * 96)
        asm volatile("nop");
}

bool state(uint32_t expected) {
    const uint32_t start = reg(0xe0001004);

    while (!(reg(i2c) & 8))
        if (reg(0xe0001004) - start > 96 * 10000)
            portaos_boot_error(0x101);

    if ((reg(i2c + 4) & 0xf8) != expected)
        portaos_boot_error(0x102);

    return true;
}

bool send(uint8_t byte, uint32_t expected) {
    reg(i2c + 8) = byte;
    reg(i2c + 0x18) = 8;

    return state(expected);
}

bool start(uint8_t address, bool repeated = false) {
    portaos::i2c_start_condition(reg(i2c), reg(i2c + 0x18), repeated);

    if (!state(repeated ? 0x10 : 8))
        return false;

    reg(i2c + 0x18) = 32;

    return send(address, (address & 1) ? 0x40 : 0x18);
}

bool finish(bool success) {
    reg(i2c) = 16;
    reg(i2c + 0x18) = 8 | 32 | 4;

    const uint32_t begin = reg(0xe0001004);

    while (reg(i2c) & 16)
        if (reg(0xe0001004) - begin > 96 * 10000)
            portaos_boot_error(0x101);

    return success;
}

bool write(uint8_t address, uint8_t value) {
    return finish(start(0xc0) && send(address, 0x28) && send(value, 0x28));
}

bool read(uint8_t address, uint8_t &value) {
    bool ok = start(0xc0) && send(address, 0x28) && start(0xc1, true);

    if (ok) {
        reg(i2c + 0x18) = 8 | 4; // NACK single received byte.
        ok = state(0x58);
        value = reg(i2c + 8);
    }

    return finish(ok);
}

bool checked(uint8_t address, uint8_t value) {
    uint8_t actual = 0;

    if (!write(address, value) || !read(address, actual))
        return false;

    if (actual != value)
        portaos_boot_error(0x103);

    return true;
}

bool clock_source() {
    // GPIO3[6:7]: core 1V8 enable and VREGMODE. RF VAA stays disabled.

    reg(0x40051410) |= 1;
    reg(0x40051530) |= 1;
    reg(0x400f6208) = 1u << 9;
    reg(0x400f6008) |= 1u << 9;
    reg(0x40086280) = 0x10;
    reg(0x400f620c) = (1u << 6) | (1u << 7);
    reg(0x400f600c) |= (1u << 6) | (1u << 7);
    reg(0x40086328) = 0x10;
    reg(0x4008632c) = 0x10;
    reg(0x4008621c) = 0xc1; // P4_7 GP_CLKIN from Si5351 CLK7.
    wait_us(10000);

    reg(0x40050080) = (1u << 24) | (1u << 11); // APB1 = IRC 12 MHz.
    reg(0x40051200) |= 1;
    reg(0x40051210) |= 1;
    reg(0x40086c84) = 0x909; // I2C0 inputs, 3 ns filter.
    reg(i2c + 0x18) = 0x6c;
    reg(i2c + 0x10) = 60;
    reg(i2c + 0x14) = 60; // 100 kHz from 12 MHz APB1.
    reg(i2c) = 64;

    uint8_t status = 0;
    bool    ready = false;

    for (unsigned n = 0; n < 100; ++n) {
        if (!read(0, status))
            return false;

        if (!(status & 0x80)) {
            ready = true;
            break;
        }

        wait_us(1000);
    }

    if (!ready)
        portaos_boot_error(0x104);

    if (!checked(3, 0xff) || !checked(9, 0xff) || !checked(15, 0))
        return false;

    for (uint8_t r = 16; r < 24; ++r)
        if (!checked(r, 0x80))
            return false;

    // Clear inherited spread spectrum and CLK7 disable state. Other outputs off.

    for (uint8_t r = 149; r <= 161; ++r)
        if (!checked(r, 0))
            return false;

    constexpr uint8_t pll[] = { 0, 1, 0, 14, 0, 0, 0, 0 }; // 25 MHz *32 = 800 MHz.

    for (uint8_t n = 0; n < sizeof(pll); ++n)
        if (!checked(26 + n, pll[n]))
            return false;

    if (!checked(25, 0) || !checked(90, 255) || !checked(91, 20) || !checked(92, 0) ||
        !checked(183, 0x80) || !checked(187, 0) || !checked(23, 0x4c) ||
        !write(177, 0xac))
        return false;

    ready = false;

    for (unsigned n = 0; n < 100; ++n) {
        if (!read(0, status))
            return false;

        if (!(status & 0xa0)) { // SYS_INIT and LOL_A; PLLB is intentionally unused.
            ready = true;
            break;
        }

        wait_us(1000);
    }

    if (!ready)
        portaos_boot_error(0x105);

    return checked(3, 0x7f); // Only CLK7, 40 MHz MCU reference.
}

bool payload_stop_requested() {
    asm volatile("dmb" ::: "memory");
    const auto &link = portaos::core_link();

    return link.stop_generation == link.generation;
}

uint32_t payload_rx_configuration() noexcept {
    const uint32_t sequence = portaos::core_link().rx_configuration;

    asm volatile("dmb" ::: "memory");
    return sequence;
}

void payload_rx_configured(uint32_t sequence) noexcept {
    asm volatile("dmb" ::: "memory");
    portaos::core_link().rx_configured = sequence;
    asm volatile("dsb\n sev" ::: "memory");
}

void payload_publish(uint32_t frames, uint32_t checksum) {
    portaos::rx_dma_processed();

    auto &link = portaos::core_link();

    link.checksum = checksum;
    asm volatile("dmb" ::: "memory");
    link.frames = frames;
}

void payload_publish_signalling(const portaos::RxSignalling *value) {
    auto &out = portaos::core_link().signalling;

    out.bursts = value->bursts;
    out.voice_sync = value->voice_sync;
    out.data_sync = value->data_sync;
    out.accepted = value->accepted;
    out.source = value->source;
    out.destination = value->destination;
    out.color_code = value->color_code;
    out.flags = value->flags;
}

[[noreturn]] void halt(uint32_t status) {
    portaos_status = status;

    auto &link = portaos::core_link();

    if (link.magic == portaos::CoreReady && link.running == 1) {
        link.audio[0] = status;
        link.audio[1] = reg(0x4000210c); // RX control, including remaining words.
        link.audio[2] = reg(0x40002110); // RX channel configuration.
        link.audio[3] = reg(0x40002104); // RX destination at failure.
        asm volatile("dmb" ::: "memory");
        link.dsp_result = portaos::DspFatal;
        asm volatile("dsb" ::: "memory");
    }

    portaos_boot_error((status & 0xff) + 1);
}
}

// Called on a known emergency stack. Never resume or acknowledge park.

extern "C" [[noreturn]] void portaos_m4_fault(uint32_t frame, uint32_t exception_return, uint32_t exception) noexcept {
    using namespace portaos;

    // Before the RAM probe, MSP is in SRAM1 and the mailbox is not validated.
    // Payload PSP or resident ETB MSP establishes that runtime has been reached.

    const bool resident_frame = frame >= 0x2000e100 && frame <= 0x20010000;
    const bool payload_frame = (exception_return & 4) && frame >= 0x10088000 && frame <= 0x1008a000;

    if (resident_frame || payload_frame) {
        auto &link = core_link();

        if (link.magic == CoreReady && link.running == 1) {
            const uint32_t cfsr = reg(0xe000ed28);
            const uint32_t core_frame = frame + ((exception_return & 16) ? 0 : 18 * 4);
            const uint32_t end = resident_frame ? 0x20010000 : 0x1008a000;
            uint32_t       pc = 0, lr = 0, interrupted = 0;

            // Stacking/unstacking/lazy-FP faults make the frame untrustworthy.

            if (!(cfsr & 0x3838) && !(core_frame & 3) && core_frame <= end - 32) {
                const auto *saved = reinterpret_cast<const volatile uint32_t *>(core_frame);

                lr = saved[5];
                pc = saved[6];
                interrupted = saved[7] & 0x1ff;
            }

            link.audio[0] = cfsr;
            link.audio[1] = pc;
            link.audio[2] = lr;
            link.audio[3] = (interrupted << 16) | exception;
            asm volatile("dmb" ::: "memory");
            link.dsp_result = DspFatal;
            asm volatile("dsb" ::: "memory");
        }
    }

    portaos_boot_error(8);
}

extern "C" [[noreturn]] void runtime_start() {
    using namespace portaos;

    if ((reg(0x40050044) & 0x1fff3083) != 0x01170080 || !(reg(0x40050040) & 1) ||
        (reg(0x40050050) & 0x1f00003d) != 0x09000008 ||
        (reg(0x4005006c) & 0x1f000001) != 0x0e000000)
        halt(0xe201);

    reg(0xe000edfc) |= 1u << 24;
    reg(0xe0001004) = 0;
    reg(0xe0001000) |= 1;

    if (!clock_source())
        halt(0xe202);

    if (!portaos_clock_200())
        halt(0xe203);

    reg(0x40051520) |= 1; // TIMER0 shares core clock, used by M0 deadlines.
    reg(0x40084004) = 2;
    reg(0x40084070) = 0;
    reg(0x4008400c) = 0;
    reg(0x40084014) = 0;
    reg(0x40084028) = 0;
    reg(0x40084004) = 1;

    if (!dma::initialize())
        halt(0xe204);

    auto &link = core_link();

    for (unsigned i = 0; i < 20; ++i)
        link.build_id[i] = __kernel_build_id[i];

    link.m4_cpu = reg(0xe000ed00);
    link.mhz = 200;
    link.request = link.response = 0;
    link.token = link.result = 0;
    link.running = 0;
    link.dsp_result = 0;
    asm volatile("dmb" ::: "memory");
    link.magic = CoreReady;

    // M0 TXEV is M4 external IRQ1. Enabled but masked with PRIMASK:
    // Idle WFI wakes on pending state; dsp_call enables IRQs for the payload.

    reg(0xe000e180) = 0xffffffff;
    reg(0xe000e184) = 0xffffffff;
    reg(0xe000e280) = 0xffffffff;
    reg(0xe000e284) = 0xffffffff;
    reg(0x40043400) = 0;
    reg(0xe000e400) = (reg(0xe000e400) & ~(0xffu << 8)) | (0xc0u << 8);
    reg(0xe000ed20) = (reg(0xe000ed20) & 0x00ffffff) | (0xe0u << 24);
    reg(0xe000e100) = 2;
    reg(0x40051490) |= 1;
    reg(0x40043404) = 0x14004000;
    asm volatile("dsb\n isb" ::: "memory");
    reg(0x40053104) = 0; // Release M0APP only after code, data banks and clocks ready.
    portaos_status = CoreReady;

    for (;;) {
        reg(0x40043400) = 0; // Clear latched M0 TXEV before checking mailbox.
        reg(0xe000e280) = 2;
        asm volatile("dsb" ::: "memory");

        const uint32_t request = link.request;

        if (request != link.response) {
            asm volatile("dmb" ::: "memory");

            if (link.command == CorePing) {
                link.result = link.token ^ PingMask;
                asm volatile("dmb" ::: "memory");
                link.response = request;
            } else if (link.command == CoreStart) {
                const uint32_t entry = link.entry;
                const uint32_t bottom = link.stack_begin, top = link.stack_end;
                const uint32_t generation = link.generation;
                const uint32_t mode = link.mode;

                // Independently bound dispatch even if mailbox metadata is bad.

                if (mode > 1 || !(entry & 1) || entry < 0x10000001 || entry >= 0x10018000 ||
                    (bottom & 7) || (top & 7) || bottom < 0x10080000 ||
                    top > 0x1008a000 || top <= bottom || top - bottom < 2048 || !generation) {
                    link.result = 0;
                    asm volatile("dmb" ::: "memory");
                    link.response = request;
                    continue;
                }

                const DspContext context { 2, sizeof(DspContext), generation, payload_stop_requested, payload_publish, audio_play, audio_stream, rx_start, rx_dma_copy, rx_stop, rx_set_worker, mode, payload_publish_signalling, audio_pcm_rx, audio_pcm_reset, payload_rx_configuration, payload_rx_configured };

                // Consume Start's latched IRQ before ACK permits M0 to send Stop.
                // Payload WFI must sleep until a new TXEV, not spin on Start.

                reg(0x40043400) = 0;
                reg(0xe000e280) = 2;
                asm volatile("dsb" ::: "memory");

                const portaos::RxSignalling empty_signalling {};

                payload_publish_signalling(&empty_signalling);
                link.frames = link.checksum = 0;
                link.dsp_result = 0;

                for (auto &value : link.audio)
                    value = 0;

                for (auto &value : link.rx_metrics)
                    value = 0;

                for (auto &value : link.audio_metrics)
                    value = 0;

                link.running = 1;
                link.result = generation;
                asm volatile("dmb" ::: "memory");
                link.response = request;
                asm volatile("dsb" ::: "memory");

                const int32_t result = dsp_call(entry, top, &context);

                // Every DMA channel must be quiescent before app RAM can be reused.

                if (!rx_worker_idle() || !audio_idle() || !rx_dma_idle() || !sgpio_idle() || !dma::idle() || (reg(0xe000e010) & 1) || reg(0xe000e100) != 2 || reg(0xe000e104) != 0 ||
                    reg(0xe000ed08) != 0x14000000)
                    halt(0xe031);

                link.dsp_result = result;
                link.entry = link.stack_begin = link.stack_end = 0;
                asm volatile("dmb" ::: "memory");
                link.running = 0; // No PC/SP/callback now points into app RAM.
            } else {
                link.result = 0;
                asm volatile("dmb" ::: "memory");
                link.response = request;
            }
        }

        asm volatile("wfi");
    }
}
