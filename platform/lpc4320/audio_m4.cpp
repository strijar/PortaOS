/* LPC4320 I2S/GPDMA setup derived from Mayhem fd78b3b159f108d866931038dfdb2c6832ea447f:
 * dmr/voice_output.cpp, gpdma.hpp, i2s.hpp, portapack_dma.hpp.
 * Copyright (C) 2014 Jared Boone, ShareBrained Technology, Inc.
 * Copyright (C) 2026 Belousov Oleg aka R1CBU
 * GPL-2.0-or-later; see licenses/GPL-2.0.txt.
 */
#include "audio_m4.hpp"
#include "platform.hpp"
#include "core_link.hpp"

namespace portaos {

namespace {

constexpr uintptr_t dma = 0x40002000, channel = dma + 0x140, i2s = 0x400a2000;
// QEMU's MPS2 board has no LPC4320 SRAM1 at 0x10080000. The peripheral
// oracle uses a separate writable MPS2 RAM window for actual buffer checks.

#ifdef PORTAOS_ORACLE_PAYLOAD
constexpr uintptr_t audio_begin = 0x20010000;
#else
constexpr uintptr_t audio_begin = 0x10080000;
#endif

constexpr uintptr_t audio_end = audio_begin + 0x8000;

bool               owned;
constexpr uint32_t transfer_control = (1u << 12) | (1u << 15) | (2u << 18) |
                                      (2u << 21) | (1u << 25) | (1u << 26) | (1u << 31);

struct Descriptor {
    uint32_t          source, destination;
    volatile uint32_t next;
    uint32_t          control;
};

static_assert(sizeof(Descriptor) == 16 && alignof(Descriptor) >= 4, "GPDMA LLI layout");

bool stopped();

// A finite queue ending in silence, never a circular replay of stale PCM.
// Descriptors are resident so even a failed DMA halt cannot retain stack LLIs.

struct Queue {
    Descriptor   descriptors[4];
    uint32_t     zero;
    uint32_t    *buffers;
    AudioFill    fill;
    AudioService service;
    void        *cookie;
    unsigned     active, tail, queued;
    bool         ended;

    uint32_t pointer(unsigned index) const noexcept {
        return reinterpret_cast<uint32_t>(&descriptors[index]);
    }

    int slot() const noexcept {
        const uintptr_t source = reg(channel);
        const uintptr_t base = reinterpret_cast<uintptr_t>(buffers);

        if (source < base || source >= base + AudioBufferWords * 4)
            return -1;

        const unsigned offset = (source - base) / 4;

        return offset % AudioStrideWords <= AudioBlockWords ? int(offset / AudioStrideWords) : -1;
    }

    int service_once() noexcept {
        if (stopped())
            return 1;

        if (!service)
            return 0;

        const int action = service(cookie);

        if (stopped())
            return 1;

        return action == 0 ? 0 : action == AudioFlush ? AudioFlush
                                                      : -7;
    }

    int prepare(uint32_t *memory, AudioFill callback, void *context, AudioService work) noexcept {
        buffers = memory;
        fill = callback;
        service = work;
        cookie = context;
        active = tail = queued = 0;
        ended = false;
        zero = 0;
        descriptors[3] = { reinterpret_cast<uint32_t>(&zero), i2s + 8, 0, (transfer_control & ~(1u << 26)) | AudioBlockWords };

        for (unsigned i = 0; i < 3; ++i) {
            int action = service_once();

            if (action)
                return action;

            const int count = fill(cookie, buffers + i * AudioStrideWords, AudioBlockWords);

            action = service_once();

            if (action)
                return action;

            if (count != 0 && count != int(AudioBlockWords))
                return -6;

            if (!count) {
                ended = true;
                break;
            }

            descriptors[i] = { reinterpret_cast<uint32_t>(buffers + i * AudioStrideWords),
                               i2s + 8,
                               pointer(3),
                               transfer_control | uint32_t(count) };

            if (queued)
                descriptors[tail].next = pointer(i);

            tail = i;
            ++queued;
        }

        return 0;
    }

    int poll() noexcept {
        const int current = slot();

        if (current < 0)
            return ended && active == tail ? 0 : -5;

        if (current == int(active))
            return 0;

        if (current != int((active + 1) % 3))
            return -5; // Guard silence or missed a whole block: underrun.

        const unsigned free = active;

        active = current;

        if (ended)
            return 0;

        // The released buffer is not linked from the tail yet. A slow callback
        // can only let DMA reach guard silence, never partially produced PCM.
        const int count = fill(cookie, buffers + free * AudioStrideWords, AudioBlockWords);

        const int action = service_once();

        if (action)
            return action;

        if (count != 0 && count != int(AudioBlockWords))
            return -6;

        if (slot() != int(active))
            return -5;

        if (!count) {
            ended = true;
            return 0;
        }

        descriptors[free] = { reinterpret_cast<uint32_t>(buffers + free * AudioStrideWords),
                              i2s + 8,
                              pointer(3),
                              transfer_control | uint32_t(count) };
        asm volatile("dsb" ::: "memory");
        descriptors[tail].next = pointer(free);
        asm volatile("dsb" ::: "memory");
        tail = free;
        return 0;
    }
} queue;

uint32_t ticks() {
    return reg(0x40084008); // Shared TIMER0, 200 MHz.
}

bool stopped() {
    const auto &link = core_link();

    return link.stop_generation == link.generation;
}

}

bool audio_idle() noexcept {
    return !owned;
}

static int32_t play(const uint32_t *samples, uint32_t count, Queue *stream) noexcept {
    const uintptr_t address = reinterpret_cast<uintptr_t>(samples);

    if (owned || !count || count > 4095 || (address & 3) || address < audio_begin ||
        address >= audio_end || count > (audio_end - address) / 4 ||
        !(reg(0x4005002c) & 1) || (reg(0xe000e010) & 1))
        return -1;

    if (stopped())
        return 1;

    reg(0x40051440) = 1; // DMA branch, direct write also works after gating.

    if (reg(dma + 0x1c))
        return -1; // No other DMA owner yet; do not reset another transfer.

    const uint32_t previous_mux = reg(0x4004311c);

    reg(0x40053100) = (1u << 19) | ~reg(0x40053150);

    const uint32_t reset_begin = ticks();

    while (!(reg(0x40053150) & (1u << 19)))
        if (ticks() - reset_begin > 200 * 10000)
            return -1;

    owned = true;
    reg(0x4004311c) = (reg(0x4004311c) & ~(3u << 20)) | (1u << 20);
    reg(dma + 0x30) = 1; // DMA enable, little endian.
    reg(dma + 8) = 4;
    reg(dma + 0x10) = 4;
    reg(channel) = address;
    reg(channel + 4) = i2s + 8;
    reg(channel + 8) = stream ? stream->descriptors[0].next : 0;
    // Burst encoding 1 means four words. TX depth 4 in an eight-word FIFO
    // guarantees room for four writes per request; encoding 4 means 32.
    reg(channel + 12) = count | transfer_control;
    reg(channel + 16) = (10u << 1) | (10u << 6) | (1u << 11);
    reg(i2s) = 0x83d9;
    reg(i2s) = 0x83c9;
    reg(i2s + 0x18) = (4u << 16) | 2; // DMAREQ2 TX at depth 4.

    // Masked WFI wakes every 1 ms when an app service is supplied, otherwise
    // every 10 ms. Callback work must be bounded; no app ISR is installed.
    reg(0xe000ed04) = 1u << 25;
    reg(0xe000e014) = (stream && stream->service ? 200000 : 2000000) - 1;
    reg(0xe000e018) = 0;
    reg(0xe000e010) = 7;
    asm volatile("dsb" ::: "memory");
    // STOP disables FIFO accesses. Start I2S before DMA can issue a write.
    reg(i2s) = 0x3c1; // Run, unmute; M0 still controls codec volume.
    asm volatile("dsb" ::: "memory");
    reg(channel + 16) |= 1;

    uint32_t begin = ticks(), previous_source = reg(channel);
    int32_t  result = 0;

    while (stream ? (reg(dma + 0x1c) & 4) : !(reg(dma + 0x14) & 4)) {
        if (stopped()) {
            result = 1;
            break;
        }

        if (reg(dma + 0x18) & 4) {
            result = -2;
            break;
        }

        if (stream) {
            result = stream->service_once();

            if (result)
                break;

            result = stream->poll();

            if (result)
                break;

            const uint32_t source = reg(channel);

            if (source != previous_source) {
                previous_source = source;
                begin = ticks();
            }
        }

        if (ticks() - begin > 200 * 300000) {
            result = -3;
            break;
        }

        reg(0xe000ed04) = 1u << 25;
        asm volatile("dsb\n wfi" ::: "memory");
    }

    if (reg(dma + 0x18) & 4)
        result = -2;
    else if (!result && stream && (!stream->ended || stream->active != stream->tail))
        result = -5;

    if (result < 0) {
        auto &link = core_link();

        link.audio[0] = reg(channel);
        link.audio[1] = reg(channel + 12);
        link.audio[2] = reg(channel + 16);
        link.audio[3] = reg(i2s + 0x10);
    }

    // Let up to eight queued stereo samples leave the FIFO before muting.
    const uint32_t drain = ticks();

    while (!result && ((reg(i2s + 0x10) >> 16) & 15))
        if (ticks() - drain > 200 * 2000) {
            result = -3;
            break;
        }

    // Flush/cancel/error must not play the remaining FIFO while DMA halts.
    if (result) {
        reg(i2s) |= 1u << 15; // DAO.MUTE; FIFO access remains enabled for quiesce.
        asm volatile("dsb" ::: "memory");
    }

    reg(channel + 16) |= 1u << 18; // Halt, finish any in-flight bus transfer.

    const uint32_t halt_begin = ticks();

    while (reg(channel + 16) & (1u << 17))
        if (ticks() - halt_begin > 200 * 10000)
            break;

    reg(channel + 16) &= ~1u;
    reg(i2s) = 0x83d9;
    reg(i2s + 0x18) = 0;
    reg(0xe000e010) = 0;
    reg(0xe000e014) = 0;
    reg(0xe000e018) = 0;
    reg(0xe000ed04) = 1u << 25;
    asm volatile("dsb" ::: "memory");

    if ((reg(channel + 16) & (1u << 17)) || (reg(dma + 0x1c) & 4))
        return -4; // owned stays true: resident refuses to park/reuse app RAM.

    reg(channel + 16) = 0;
    reg(channel) = reg(channel + 4) = reg(channel + 8) = reg(channel + 12) = 0;
    reg(dma + 8) = 4;
    reg(dma + 0x10) = 4;
    asm volatile("dsb" ::: "memory");
    reg(dma + 0x30) = 0;
    reg(0x4004311c) = previous_mux;
    reg(0x40051440) = 3; // AUTO first, then RUN off (UM10503 13.5.3).
    reg(0x40051440) = 2;
    owned = false;
    return result;
}

int32_t audio_play(const uint32_t *samples, uint32_t count) noexcept {
    return play(samples, count, nullptr);
}

int32_t audio_stream(uint32_t *buffers, AudioFill fill, void *cookie, AudioService service) noexcept {
    const uintptr_t address = reinterpret_cast<uintptr_t>(buffers);

    if (owned || !fill || (address & 3) || address < audio_begin ||
        address > audio_end - AudioBufferWords * 4)
        return -1;

    if (stopped())
        return 1;

    int32_t result = queue.prepare(buffers, fill, cookie, service);

    if (!result && queue.queued)
        result = play(buffers, queue.descriptors[0].control & 0xfff, &queue);

    if (!owned) {
        if (result == AudioFlush)
            for (unsigned i = 0; i < AudioBufferWords; ++i)
                buffers[i] = 0;

        queue.service = nullptr;
        queue.fill = nullptr;
        queue.cookie = nullptr;
        queue.buffers = nullptr;
    }

    return result;
}

}
