#include "platform.hpp"
#include "core_link.hpp"
#include "boot_trace.hpp"
#include "m4_payload.hpp"
#include "m4_identity.hpp"

extern "C" {
volatile uint32_t portaos_status;
}

namespace portaos {

volatile uint32_t &reg(uintptr_t address) noexcept {
    return *reinterpret_cast<volatile uint32_t *>(address);
}

bool m4_ping(uint32_t token) noexcept {
    auto &link = core_link();

    if (!dsp_parked())
        return false;

    const uint32_t sequence = link.request + 1;
    const uint32_t start = cycle_count();

    link.command = CorePing;
    link.token = token;
    asm volatile("dmb" ::: "memory");
    link.request = sequence;
    asm volatile("dsb\n sev" ::: "memory");

    while (link.response != sequence)
        if (cycle_count() - start > core_mhz * 10000)
            return false;

    asm volatile("dmb" ::: "memory");
    return link.result == (token ^ PingMask);
}

bool platform_init() noexcept {
    const auto &link = core_link();

    // M4 completed the RAM probe, core/SPIFI clock transition and TIMER0 setup.

    if (((reg(0xe000ed00) >> 4) & 0xfff) != 0xc20 || link.magic != CoreReady ||
        ((link.m4_cpu >> 4) & 0xfff) != 0xc24 || link.mhz != core_mhz ||
        reg(0x40050044) != 0x04091880 ||
        !(reg(0x40050040) & 1))
        return false;

    for (unsigned i = 0; i < 20; ++i)
        if (link.build_id[i] != expected_m4_build_id[i])
            return false;

    return cycle_counter_start() && m4_ping(0x424f4f54);
}

void delay_us(uint32_t us) noexcept {
    while (us--) {
        const uint32_t start = cycle_count();

        while (cycle_count() - start < core_mhz)
            asm volatile("nop");
    }
}

bool cycle_counter_start() noexcept {
    const uint32_t before = cycle_count();

    // Do not wait on a possibly stopped timer to validate the timer itself.

    for (unsigned i = 0; i < 100; ++i)
        asm volatile("nop");

    return cycle_count() != before;
}

void delay_ms(uint32_t ms) noexcept {
    while (ms--)
        delay_us(1000);
}

[[noreturn]] void stop(uint32_t status) noexcept {
    asm volatile("cpsid i" ::: "memory");
    portaos_status = status;

    portaos_boot_error(status == 0xe001 ? 6 : 7);
}
}

namespace portaos {

bool dsp_parked() noexcept {
    const auto &link = core_link();
    const bool  parked = link.running == 0 && link.request == link.response;

    asm volatile("dmb" ::: "memory");
    return parked;
}

bool dsp_start(uint32_t entry, uint32_t stack_begin, uint32_t stack_end, uint32_t mode) noexcept {
    auto &link = core_link();

    if (mode > 1 || !dsp_parked())
        return false;

    uint32_t generation = link.generation + 1;

    if (!generation)
        ++generation;

    link.rx_configuration = link.rx_configured = 0;
    link.mode = mode;
    link.entry = entry;
    link.stack_begin = stack_begin;
    link.stack_end = stack_end;
    link.generation = generation;
    link.stop_generation = 0;
    link.command = CoreStart;

    const uint32_t sequence = link.request + 1;
    const uint32_t begin = cycle_count();

    asm volatile("dmb" ::: "memory");
    link.request = sequence;
    asm volatile("dsb\n sev" ::: "memory");

    while (link.response != sequence)
        if (cycle_count() - begin > core_mhz * 100000)
            stop(0xe030); // Never reuse memory after an ambiguous Start timeout.

    asm volatile("dmb" ::: "memory");
    return link.result == generation;
}

bool dsp_rx_configure() noexcept {
    auto &link = core_link();

    if (!link.running || link.mode != 1 || link.request != link.response ||
        link.stop_generation == link.generation || link.dsp_result == DspFatal)
        return false;

    const uint32_t sequence = link.rx_configuration + 1;
    const uint32_t begin = cycle_count();

    asm volatile("dmb" ::: "memory");
    link.rx_configuration = sequence;
    asm volatile("dsb\n sev" ::: "memory");

    while (link.rx_configured != sequence) {
        if (!link.running || link.dsp_result == DspFatal ||
            cycle_count() - begin > core_mhz * 100000)
            return false;
    }

    asm volatile("dmb" ::: "memory");
    return true;
}

bool dsp_stop() noexcept {
    auto &link = core_link();

    if (link.request != link.response)
        return false;

    if (!link.running)
        return true;

    link.stop_generation = link.generation;
    asm volatile("dsb\n sev" ::: "memory");

    const uint32_t begin = cycle_count();

    while (link.running)
        if (cycle_count() - begin > core_mhz * 500000)
            return false;

    asm volatile("dmb" ::: "memory");
    return dsp_parked();
}

bool dsp_status(DspStatus *status) noexcept {
    if (!status)
        return false;

    const auto &link = core_link();
    uint32_t    before;

    // M4 publishes checksum before frames; completed self-test then holds both
    // fixed until Stop. Retrying avoids a frame change during the snapshot.

    do {
        before = link.frames;
        asm volatile("dmb" ::: "memory");
        const int32_t result = link.dsp_result;

        asm volatile("dmb" ::: "memory");
        *status = {
            link.generation,
            link.running,
            before,
            link.checksum,
            result,
            { link.audio[0], link.audio[1], link.audio[2], link.audio[3] },
            { link.rx_metrics[0], link.rx_metrics[1], link.rx_metrics[2], link.rx_metrics[3] },
            { link.signalling.bursts, link.signalling.voice_sync, link.signalling.data_sync, link.signalling.accepted, link.signalling.source, link.signalling.destination, link.signalling.color_code, link.signalling.flags },
            { link.audio_metrics[0], link.audio_metrics[1], link.audio_metrics[2], link.audio_metrics[3] }
        };
        asm volatile("dmb" ::: "memory");
    } while (before != link.frames);

    return true;
}
}
