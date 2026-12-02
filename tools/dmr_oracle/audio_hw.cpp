// Run the actual M4 DMA service with modeled peripheral registers and real
// Cortex-M4 SysTick/WFI. This checks control/cleanup, not an electrical I2S bus.
#include "platform/lpc4320/audio_m4.hpp"
#include "platform/lpc4320/dma_m4.hpp"
#include "platform/lpc4320/core_link.hpp"
#include "boards/h4m/audio.hpp"
#include <cstdint>

namespace {

struct Cell {
    uintptr_t address;
    uint32_t  value;
} cells[112];

unsigned used, mode, timer_reads;
uint32_t now;
bool     codec_test, clock_access_fault, stream_test;
bool     pcm_test, pcm_nonzero, pcm_valid, pcm_flushed;
unsigned pcm_mode, pcm_services, pcm_fills;
unsigned stream_mode, stream_ticks, fill_calls, played_blocks;
uint32_t saved_guard;
unsigned service_calls;
bool     service_period_ok, mute_before_halt, played_valid;
bool     shared_dma, shared_fault;

constexpr uint32_t reset_sentinel = 0xa5a00000;

uint32_t &cell(uintptr_t address) {
    for (unsigned i = 0; i < used; ++i)
        if (cells[i].address == address)
            return cells[i].value;

    cells[used] = { address, 0 };
    return cells[used++].value;
}

void request_stop() {
    portaos::core_link().stop_generation = portaos::core_link().generation;
    cell(0x40043400) = 1;
    asm volatile("dmb" ::: "memory");
    *reinterpret_cast<volatile uint32_t *>(0xe000e200) = 2;
    asm volatile("dsb\n isb" ::: "memory");
}

void controller_fixture() {
    cell(0x40051440) = 1;
    cell(0x40002030) = 1;
    cell(0x40053100) = reset_sentinel;
}

void rx_fixture() {
    controller_fixture();
    cell(0x40002100) = 0x40101100;
    cell(0x40002104) = 0x20020000;
    cell(0x40002108) = 0x20023f00;
    cell(0x4000210c) = 0x89480400;
    cell(0x40002110) = 1;
    cell(0x40002014) = cell(0x40002018) = 1;
    cell(0x4004311c) = 0x12345678;
    shared_fault = false;
    shared_dma = true;
}

void advance_dma() {
    if (!(cell(0x40002150) & 1))
        return;

    if (!pcm_test && cell(0x40002140) >= 0x20010000 && cell(0x40002140) < 0x20018000) {
        if (*reinterpret_cast<const uint32_t *>(cell(0x40002140)) != (0x12340000 | stream_mode))
            played_valid = false;
        ++played_blocks;
    }

    const uint32_t next = cell(0x40002148);

    if (next) {
        const auto *descriptor = reinterpret_cast<const volatile uint32_t *>(next);

        cell(0x40002140) = descriptor[0];
        cell(0x40002144) = descriptor[1];
        cell(0x40002148) = descriptor[2];
        cell(0x4000214c) = descriptor[3];

        if (stream_mode == 7 && played_blocks == 2)
            cell(0x40002148) = saved_guard; // DMA fetched the old tail link before publication.
    } else
        cell(0x40002150) &= ~1u;

    cell(0x40002014) |= 4; // Sticky per-descriptor TC must not end the stream.
}

int32_t fill_stream(void *, uint32_t *buffer, uint32_t capacity) noexcept {
    ++fill_calls;

    for (unsigned i = 0; i < capacity; ++i)
        buffer[i] = 0x12340000 | stream_mode;

    if (stream_mode == 8)
        return 1; // Short blocks are rejected: polling requires full 10 ms slots.

    if (stream_mode == 1 && fill_calls == 4) {
        advance_dma();
        advance_dma(); // Slow producer: reach guard, never a partial PCM slot.
    }

    if (stream_mode == 5 && fill_calls == 4)
        return -1;

    return fill_calls <= (stream_mode == 6 ? 1u : stream_mode == 7 ? 4u
                                                                   : 9u)
               ? int32_t(capacity)
               : 0;
}

int32_t service_stream(void *) noexcept {
    ++service_calls;

    // RX owns a different DMAMUX field and may change it during audio.
    cell(0x4004311c) = (cell(0x4004311c) & ~3u) | 3;

    if (cell(0x40002150) & 1) {
        if (*reinterpret_cast<volatile uint32_t *>(0xe000e014) != 199999)
            service_period_ok = false;
    }

    if (stream_mode == 11)
        return portaos::AudioFlush;

    if (stream_mode == 12 && fill_calls == 1)
        return portaos::AudioFlush;

    if (stream_mode == 13 && fill_calls >= 4)
        return portaos::AudioFlush;

    if (stream_mode == 17 && stream_ticks >= 3 && !played_blocks) {
        advance_dma();
        advance_dma(); // Slow service misses a PCM slot: must fail, not replay.
    }

    if (stream_ticks >= 3) {
        if (stream_mode == 9)
            return portaos::AudioFlush;

        if (stream_mode == 10)
            return -1;

        if (stream_mode == 15)
            return 99;

        if (stream_mode == 16) {
            request_stop();
            return portaos::AudioFlush;
        }
    }
    return 0;
}

int32_t fill_pcm(void *, int16_t *output, uint32_t capacity) noexcept {
    ++pcm_fills;

    if (capacity != portaos::AudioPcmFrame)
        pcm_valid = false;

    if (pcm_mode == 0 || (pcm_mode == 2 && pcm_fills > 4))
        return 0;

    for (unsigned i = 0; i < capacity; ++i)
        output[i] = 1000;

    return pcm_mode == 6 ? 1 : int32_t(capacity);
}

int32_t service_pcm(void *) noexcept {
    ++pcm_services;

    if (pcm_mode == 3 && pcm_fills && !pcm_flushed) {
        pcm_flushed = true;
        portaos::audio_pcm_reset();
        return portaos::AudioFlush; // Discard this frame; keep the same DMA session.
    }

    if (pcm_mode == 4)
        return -1;

    now += pcm_mode == 7 ? 600000 : 266600;

    if (pcm_mode != 8) {
        const auto *words = reinterpret_cast<const uint32_t *>(cell(0x40002140));

        for (unsigned i = 0; i < 32; ++i) {
            const uint32_t value = words[i];

            if (uint16_t(value) != uint16_t(value >> 16) || uint16_t(value) > 1000)
                pcm_valid = false;

            pcm_nonzero |= value != 0;
        }

        advance_dma();

        if (pcm_mode == 5)
            cell(0x40002018) |= 4;

        portaos::audio_dma_irq();
    }

    if (pcm_services >= 240 && pcm_mode != 8)
        request_stop();

    return 0;
}

int pcm_hw_test() {
    constexpr int expected[] = { 1, 1, 1, 1, -7, -2, -6, -8, -3 };

    pcm_test = true;
    *reinterpret_cast<volatile uint32_t *>(0xe000e100) = 4;

    for (pcm_mode = 0; pcm_mode < 9; ++pcm_mode) {
        used = timer_reads = now = pcm_services = pcm_fills = 0;
        pcm_nonzero = pcm_flushed = false;
        pcm_valid = true;
        rx_fixture();
        cell(0x4005002c) = 1;
        portaos::core_link().generation = 7;
        portaos::core_link().stop_generation = 0;

        for (auto &metric : portaos::core_link().audio_metrics)
            metric = 0;

        auto *samples = reinterpret_cast<int16_t *>(0x20010000);

        for (unsigned i = 0; i < portaos::AudioPcmSamples + 2; ++i)
            samples[i] = 0x1234;

        const int result = portaos::audio_pcm_rx(samples, fill_pcm, nullptr, service_pcm);

        if (result != expected[pcm_mode] || !pcm_valid || shared_fault || !portaos::audio_idle())
            return 220 + pcm_mode;

        for (unsigned i = 0; i < portaos::AudioPcmSamples; ++i)
            if (samples[i])
                return 230;

        if (samples[portaos::AudioPcmSamples] != 0x1234 || samples[portaos::AudioPcmSamples + 1] != 0x1234)
            return 231;

        if (pcm_mode <= 2 && (pcm_nonzero != (pcm_mode != 0) ||
                              portaos::core_link().audio_metrics[2] != (pcm_mode == 2 ? 1u : 0u)))
            return 232 + pcm_mode;

        if (pcm_mode == 3 && (!pcm_flushed || !pcm_nonzero ||
                              portaos::core_link().audio_metrics[1] != pcm_fills - 1))
            return 235;

        if (cell(0x40002140) || cell(0x40002148) || cell(0x400a2018))
            return 236;

        shared_dma = false;
        cell(0x40002110) = 0;
    }

    pcm_test = false;
    return 0;
}

}

namespace portaos {

volatile uint32_t &reg(uintptr_t address) noexcept {
    if (shared_dma) {
        // Check every access: even a transient global reset/disable would
        // interrupt RX. Model W1C without losing another channel's IRQs.
        if (cell(0x40051440) != 1 || cell(0x40002030) != 1 ||
            cell(0x40053100) != reset_sentinel ||
            cell(0x40002100) != 0x40101100 || cell(0x40002104) != 0x20020000 ||
            cell(0x40002108) != 0x20023f00 || cell(0x4000210c) != 0x89480400 ||
            cell(0x40002110) != 1 || ((cell(0x40002008) | cell(0x40002010)) & ~4u))
            shared_fault = true;

        cell(0x40002014) &= ~cell(0x40002008);
        cell(0x40002018) &= ~cell(0x40002010);
        cell(0x40002008) = cell(0x40002010) = 0;
    }

    if (stream_test && (cell(0x40002150) & 1) &&
        *reinterpret_cast<volatile uint32_t *>(0xe000e014) != 199999)
        service_period_ok = false;

    if (codec_test) {
        // WM8731 ACK-only I2C fixture. Reads advance completed transactions;
        // codec analog behaviour is outside this ordering test.
        if (address == 0x400a1000) {
            auto &control = cell(address);
            auto &status = cell(address + 4);
            auto &clear = cell(address + 0x18);

            if (control & 32) {
                control = 8;
                status = 8;
            } else if (control & 16)
                control = 0;
            else if (clear & 8) {
                control = 8;
                status = status == 8 ? 0x18 : 0x28;
            }

            clear = 0;
        }

        // CCU branch registers require their upstream clock (UM10503 13.2).
        if (address == 0x40052100 && (cell(0x400500c0) & 1))
            clock_access_fault = true;
    }

    // DMA can issue its first FIFO write immediately after channel enable.
    // UM10503 DAO.STOP disables FIFO accesses; reject this ordering even if
    // software clears STOP in the very next MMIO write.
    if ((cell(0x40002150) & 1) && (cell(0x400a2000) & 0x18))
        cell(0x40002018) |= 4;

    // A request at TX depth 4 guarantees four free words, not 32. Model a
    // fast DMA burst with no concurrent serial drain. Oversized bursts fill
    // the eight-word FIFO; the following write fails. The later status read
    // sees an empty FIFO again, as in the owner's captured failure.
    if (!codec_test && (cell(0x40002150) & 1)) {
        constexpr unsigned bursts[] = { 1, 4, 8, 16, 32, 64, 128, 256 };
        const unsigned     burst = bursts[(cell(0x4000214c) >> 15) & 7];
        const unsigned     depth = (cell(0x400a2018) >> 16) & 15;

        if (depth <= 8 && burst > 8 - depth) {
            cell(0x40002018) |= 4;
            cell(0x40002140) += 13 * 4; // Replay captured prefetch, not a bus timing model.
            cell(0x4000214c) -= 8;
            cell(0x40002150) &= ~1u;
            cell(0x400a2010) = 7;
        }
    }

    if (stream_test && stream_mode >= 9 && stream_mode != 14 && (cell(0x40002150) & (1u << 18)) && !(cell(0x400a2000) & (1u << 15)))
        mute_before_halt = false;

    if (address >= 0xe0000000)
        return *reinterpret_cast<volatile uint32_t *>(address);

    if (address == 0x40084008 && pcm_test)
        return now;

    if (address == 0x40084008) {
        now += stream_test ? 200000 : 2000000;
        ++timer_reads;

        if (stream_test) {
            ++stream_ticks;

            if (!saved_guard && (cell(0x40002150) & 1) && stream_mode == 7) {
                const auto *second = reinterpret_cast<const uint32_t *>(cell(0x40002148));
                const auto *third = reinterpret_cast<const uint32_t *>(second[2]);

                saved_guard = third[2];
            }

            if (stream_mode != 4 && stream_ticks % 10 == 0)
                advance_dma();

            if (stream_ticks == 3 && stream_mode == 2) {
                cell(0x40002018) |= 4;
                cell(0x40002150) &= ~1u;
            }

            if (stream_ticks == 3 && stream_mode == 3)
                request_stop();

            if (stream_ticks == 3 && stream_mode == 18)
                cell(0x40002150) &= ~1u; // Unexpected finite-chain end.

        } else if (timer_reads == 3) {
            if (mode == 0) {
                cell(0x40002014) |= 4;
                cell(0x40002150) &= ~1u;
            }

            if (mode == 1 || mode == 4)
                cell(0x40002018) |= 4;

            if (mode == 3)
                request_stop();

            if (mode == 4)
                cell(0x40002150) |= 1u << 17;
        }

        return now;
    }

    if (address == 0x4000201c) {
        uint32_t enabled = 0;

        for (unsigned index = 0; index < 8; ++index)
            if (cell(0x40002110 + index * 0x20) & 1)
                enabled |= 1u << index;

        cell(address) = enabled;
    }

    return cell(address);
}

}

namespace portaos {

void delay_us(uint32_t) noexcept {
}

void delay_ms(uint32_t) noexcept {
}

namespace lcd {

void audio_reset(bool) noexcept {
}

}

}

int audio_hw_test() {
    // Boot initialization refuses inherited ENABLE or ACTIVE channels and
    // times out on failed reset; no app RAM may be released in these states.
    cell(0x40053100) = reset_sentinel;
    cell(0x40002110) = 1;

    if (portaos::dma::initialize() || cell(0x40053100) != reset_sentinel || portaos::dma::idle())
        return 200;

    cell(0x40002110) = 1u << 17;

    if (portaos::dma::initialize() || cell(0x40053100) != reset_sentinel)
        return 201;

    cell(0x40002110) = 0;

    if (portaos::dma::initialize())
        return 202;

    cell(0x40053150) = 0xffffffff;

    if (!portaos::dma::initialize() || !portaos::dma::idle())
        return 203;

    controller_fixture();

    if (!portaos::dma::initialize() || cell(0x40053100) != reset_sentinel)
        return 204;

    for (unsigned index = 0; index < 8; ++index) {
        cell(0x40002110 + index * 0x20) = 1;

        if (portaos::dma::idle())
            return 205;

        cell(0x40002110 + index * 0x20) = 1u << 17;

        if (portaos::dma::idle())
            return 206;

        cell(0x40002110 + index * 0x20) = 0;
    }

    cell(0x40002030) = 3; // Incompatible AHB endianness must not be repaired live.

    if (portaos::dma::ready() || portaos::dma::initialize() || portaos::dma::idle())
        return 207;

    controller_fixture();
    cell(0x40051440) = 0;

    if (portaos::dma::ready() || portaos::dma::idle())
        return 208;

    controller_fixture();
    codec_test = true;
    cell(0x4005002c) = 1;
    cell(0x40053154) = 0xffffffff;
    cell(0x40086300) = 0x51;
    cell(0x40086304) = 0x52;
    cell(0x40086308) = 0x53;

    for (unsigned attempt = 0; attempt < 2; ++attempt) {
        if (portaos::audio::prepare() != 1 || !portaos::audio::volume(0))
            return 50;

        // PortaPack routes I2S0 to P3_0/1/2, not P6_0/1/2. SCU groups
        // have a 0x80 stride; preserve unrelated P6 pin configuration.
        if (cell(0x40086180) != 0x42 || cell(0x40086184) != 0x40 ||
            cell(0x40086188) != 0 || cell(0x40086300) != 0x51 ||
            cell(0x40086304) != 0x52 || cell(0x40086308) != 0x53)
            return 53;

        portaos::audio::shutdown();

        if (clock_access_fault)
            return 51;

        if (!(cell(0x400500c0) & 1) || !(cell(0x40050030) & 1))
            return 52;
    }

    codec_test = false;

    used = timer_reads = now = 0;
    controller_fixture();
    cell(0x4005002c) = 1;
    cell(0x40002150) = 1u << 17;
    cell(0x40002140) = 0x20017ff0;
    portaos::core_link().generation = 7;
    portaos::core_link().stop_generation = 0;

    if (portaos::audio_play(reinterpret_cast<const uint32_t *>(0x20010000), 32) != -1 ||
        cell(0x40002150) != (1u << 17) || cell(0x40002140) != 0x20017ff0)
        return 213; // Audio must not overwrite an active channel 2.

    stream_test = true;

    constexpr int stream_expected[] = { 0, -5, -2, 1, -3, -6, 0, -5, -6, 2, -7, 2, 2, 2, 0, -7, 1, -5, -5 };

    for (stream_mode = 0; stream_mode < 19; ++stream_mode) {
        used = timer_reads = now = stream_ticks = fill_calls = played_blocks = saved_guard = service_calls = 0;
        rx_fixture();
        service_period_ok = mute_before_halt = played_valid = true;

        auto *buffers = reinterpret_cast<uint32_t *>(0x20010000);

        for (unsigned i = 0; i < portaos::AudioBufferWords; ++i)
            buffers[i] = 0x77777777;

        cell(0x4005002c) = 1;
        cell(0x40053150) = 0xffffffff;
        portaos::core_link().generation = 7;
        portaos::core_link().stop_generation = 0;

        const int result = portaos::audio_stream(reinterpret_cast<uint32_t *>(0x20010000), fill_stream, nullptr, stream_mode >= 9 ? service_stream : nullptr);

        if (result != stream_expected[stream_mode])
            return 70 + stream_mode;

        if (result == -5) {
            const unsigned reason = stream_mode == 1 ? 3 : stream_mode == 7 ? 1
                                                       : stream_mode == 17  ? 2
                                                                            : 4;

            if ((portaos::core_link().audio[3] & 0xffff0000u) != (0xa5000000u | (reason << 16)))
                return 214;
        }

        if (!portaos::audio_idle() || cell(0x40002140) || cell(0x40002148))
            return 80 + stream_mode;

        if (portaos::dma::idle() || shared_fault ||
            !(cell(0x40002014) & 1) || !(cell(0x40002018) & 1) ||
            (cell(0x4004311c) != (stream_mode >= 9 ? 0x1234567b : 0x12345678)))
            return 209;

        shared_dma = false;
        cell(0x40002110) = 0;

        if (!portaos::dma::idle())
            return 210;

        if (!service_period_ok)
            return 120 + stream_mode;

        if (!mute_before_halt)
            return 150 + stream_mode;

        if (!played_valid)
            return 180 + stream_mode;

        if (stream_mode >= 9 && !service_calls)
            return 111;

        if ((stream_mode == 9 || stream_mode == 10 || stream_mode == 15 || stream_mode == 16) && (played_blocks || fill_calls != 3))
            return 112;

        if ((stream_mode == 11 && fill_calls != 0) || (stream_mode == 12 && fill_calls != 1))
            return 113;

        if (stream_mode == 13 && (fill_calls != 4 || played_blocks != 1))
            return 114;

        if (stream_mode == 14 && played_blocks != 9)
            return 115;

        if (result == portaos::AudioFlush) {
            for (unsigned i = 0; i < portaos::AudioBufferWords; ++i)
                if (buffers[i])
                    return 116;
        }

        if ((stream_mode == 0 && played_blocks != 9) || (stream_mode == 6 && played_blocks != 1))
            return 90 + stream_mode;
    }

    stream_test = false;

    const int pcm_result = pcm_hw_test();

    if (pcm_result)
        return pcm_result;

    constexpr int expected[] = { 0, -2, -3, 1, -4 };

    for (mode = 0; mode < 5; ++mode) {
        used = timer_reads = now = 0;
        rx_fixture();
        cell(0x4005002c) = 1;
        cell(0x40053150) = 0xffffffff;
        cell(0x4004311c) = 0x12345678;
        portaos::core_link().generation = 7;
        portaos::core_link().stop_generation = 0;

        const int result = portaos::audio_play(reinterpret_cast<const uint32_t *>(0x20010000), 2883);

        if (mode == 1 && (portaos::core_link().audio[0] != 0x20010000 ||
                          (portaos::core_link().audio[1] & 0xfff) != 2883 ||
                          portaos::core_link().audio[2] == 0))
            return 60; // Snapshot survives clearing the actual DMA registers.

        if (result != expected[mode])
            return 10 + mode;

        if (portaos::dma::idle() || shared_fault ||
            !(cell(0x40002014) & 1) || !(cell(0x40002018) & 1))
            return 211;

        shared_dma = false;
        cell(0x40002110) = 0;

        if (portaos::dma::idle() != (mode != 4))
            return 212;

        if ((*reinterpret_cast<volatile uint32_t *>(0xe000e010) & 1) || cell(0x400a2018))
            return 20 + mode;

        if (mode != 4) {
            if (!portaos::audio_idle() || cell(0x40002140) || cell(0x40002144) ||
                cell(0x40002148) || cell(0x40002150) || cell(0x4004311c) != 0x12345678)
                return 30 + mode;
        } else if (portaos::audio_idle())
            return 40; // Stuck active channel must prevent park and unloading.
    }

    return 0;
}
