/* LPC4320 I2S/GPDMA setup derived from Mayhem fd78b3b159f108d866931038dfdb2c6832ea447f:
 * dmr/voice_output.cpp, gpdma.hpp, i2s.hpp, portapack_dma.hpp.
 * Copyright (C) 2014 Jared Boone, ShareBrained Technology, Inc.
 * Copyright (C) 2026 Belousov Oleg aka R1CBU
 * GPL-2.0-or-later; see licenses/GPL-2.0.txt.
 */

#include "audio_m4.hpp"
#include "platform.hpp"
#include "core_link.hpp"
#include "dma_m4.hpp"
#include "interrupts.hpp"
#include "pcm_ring.hpp"

namespace portaos {

namespace {

constexpr uintptr_t dma_base = 0x40002000, channel = dma_base + 0x140, i2s = 0x400a2000;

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

    int underrun(unsigned reason) const noexcept {
        auto &audio = core_link().audio;

        // Capture at the rejecting branch, before halt/cleanup. Tag distinguishes
        // this layout from RX/fatal snapshots in the same mailbox words.

        audio[0] = reg(channel);
        audio[1] = reg(channel + 8);
        audio[2] = reg(channel + 12);
        audio[3] = 0xa5000000u | (reason << 16) | (active << 8) | tail;
        return -5;
    }

    int poll() noexcept {
        const int current = slot();

        if (current < 0)
            return ended && active == tail ? 0 : underrun(1);

        if (current == int(active))
            return 0;

        if (current != int((active + 1) % 3))
            return underrun(2); // Poll skipped a whole PCM slot.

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
            return underrun(3);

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

// Two 32-word stereo DMA buffers; the application supplies a mono/8 kHz ring.

struct RxAudio {
    static constexpr unsigned Words = 32;
    Descriptor                descriptors[2];
    uint32_t                  samples[2][Words];
    PcmRing                   pcm;
    AudioPcmFill              fill;
    volatile bool             enabled;
    volatile int              error;
    uint32_t                  last_irq;

    // Mayhem executes interpolation from RAM. Use the existing resident
    // copy range, initialized before IRQs and never overlaid by an app.

    __attribute__((section(".rx_copy"), noinline)) void consume(unsigned index) noexcept {
        const uint32_t before = pcm.underruns();

        for (unsigned i = 0; i < Words; ++i) {
            const uint16_t value = pcm.sample24k();

            samples[index][i] = uint32_t(value) * 0x10001u;
        }

        core_link().audio_metrics[2] += pcm.underruns() - before;
    }

    void clear() noexcept {
        // Caller masks IRQs. DMA remains live and may read aligned zero words,
        // exactly as Mayhem reset_audio(); no descriptor or app RAM is released.

        pcm.clear();

        for (auto &buffer : samples)
            for (auto &sample : buffer)
                sample = 0;
    }

    void prepare() noexcept {
        enabled = false;
        error = 0;

        for (unsigned i = 0; i < 2; ++i) {
            consume(i);
            descriptors[i] = { reinterpret_cast<uint32_t>(samples[i]), i2s + 8, reinterpret_cast<uint32_t>(&descriptors[1 - i]), transfer_control | Words };
        }
    }

    int poll() noexcept {
        if (error)
            return error;

        int16_t *output = pcm.write_frame();

        if (!output)
            return 0;

        // IRQ may consume published samples during decode, but cannot see
        // this frame until commit. RX service rejects stale generations first.

        const int      count = fill(queue.cookie, output, AudioPcmFrame);
        InterruptGuard guard;

        // The RX owner may reset during fill. Check epoch and publish while
        // serialized against RX; no decoder or IQ work is called under this lock.

        const int action = queue.service_once();

        if (action)
            return action;

        if (count != 0 && count != int(AudioPcmFrame))
            return -6;

        if (count) {
            asm volatile("dmb" ::: "memory");
            pcm.commit();
            ++core_link().audio_metrics[1];
        }

        return error;
    }
} rx_audio;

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

static int32_t play(const uint32_t *samples, uint32_t count, Queue *stream, bool receive = false) noexcept {
    const uintptr_t address = reinterpret_cast<uintptr_t>(samples);

    if (owned || !count || count > 4095 || (address & 3) || address < audio_begin ||
        address >= audio_end || count > (audio_end - address) / 4 ||
        !(reg(0x4005002c) & 1) || (reg(0xe000e010) & 1))
        return -1;

    if (stopped())
        return 1;

    if (!portaos::dma::ready() || (reg(dma_base + 0x1c) & 4) ||
        (reg(channel + 16) & ((1u << 17) | 1u)))
        return -1; // Channel 2 is exclusive; other channels may keep running.

    const uint32_t mux_mask = 3u << 20;
    const uint32_t previous_mux = reg(0x4004311c) & mux_mask;

    owned = true;
    reg(0x4004311c) = (reg(0x4004311c) & ~(3u << 20)) | (1u << 20);
    reg(dma_base + 8) = 4;
    reg(dma_base + 0x10) = 4;

    if (receive)
        rx_audio.prepare();

    reg(channel) = receive ? rx_audio.descriptors[0].source : address;
    reg(channel + 4) = i2s + 8;
    reg(channel + 8) = receive ? rx_audio.descriptors[0].next : stream ? stream->descriptors[0].next
                                                                       : 0;
    // Burst encoding 1 means four words. TX depth 4 in an eight-word FIFO
    // guarantees room for four writes per request; encoding 4 means 32.

    reg(channel + 12) = (receive ? RxAudio::Words : count) | transfer_control;
    reg(channel + 16) = (10u << 1) | (10u << 6) | (1u << 11) | (receive ? (1u << 14) | (1u << 15) : 0);
    reg(i2s) = 0x83d9;
    reg(i2s) = 0x83c9;
    reg(i2s + 0x18) = (4u << 16) | 2; // DMAREQ2 TX at depth 4.

    // Poll each 10 ms stream slot every 1 ms, including without a service.
    // One-shot keeps 10 ms wakes. Callback work must be bounded; no app ISR.

    reg(0xe000ed04) = 1u << 25;
    reg(0xe000e014) = (stream ? 200000 : 2000000) - 1;
    reg(0xe000e018) = 0;
    reg(0xe000e010) = 7;

    asm volatile("dsb" ::: "memory");
    // STOP disables FIFO accesses. Start I2S before DMA can issue a write.
    reg(i2s) = 0x3c1; // Run, unmute; M0 still controls codec volume.
    asm volatile("dsb" ::: "memory");

    if (receive) {
        rx_audio.last_irq = ticks();
        rx_audio.enabled = true;
    }

    reg(channel + 16) |= 1;

    uint32_t begin = ticks();
    uint32_t previous_progress = receive ? core_link().audio_metrics[0] : reg(channel);
    int32_t  result = 0;

    while (stream ? (reg(dma_base + 0x1c) & 4) : !(reg(dma_base + 0x14) & 4)) {
        if (stopped()) {
            result = 1;
            break;
        }

        if (reg(dma_base + 0x18) & 4) {
            result = -2;
            break;
        }

        if (stream) {
            result = stream->service_once();

            if (!result)
                result = receive ? rx_audio.poll() : stream->poll();

            if (receive && result == AudioFlush) {
                audio_pcm_reset();
                result = 0;
            } else if (result)
                break;

            // Circular DMA may revisit the same source address between polls.
            // Its completed-block counter proves progress without that alias.

            const uint32_t progress = receive ? core_link().audio_metrics[0] : reg(channel);

            if (progress != previous_progress) {
                previous_progress = progress;
                begin = ticks();
            }
        }

        if (ticks() - begin > 200 * 300000) {
            result = -3;
            break;
        }

        // Foreground services PCM while PendSV owns RX. Polling is the
        // bare-metal adapter for Mayhem's event loop; IRQs remain enabled.

        if (receive)
            continue;

        // Check Stop with IRQs masked: IRQ1 cannot be consumed between the
        // mailbox check and WFI. SysTick remains a periodic bounded wake.

        InterruptGuard guard;

        reg(0xe000ed04) = 1u << 25;

        if (!stopped())
            asm volatile("dsb\n wfi" ::: "memory");
    }

    if ((reg(dma_base + 0x18) & 4) || (receive && rx_audio.error == -2))
        result = -2;
    else if (!result && receive)
        result = -8;
    else if (!result && stream && !receive && (!stream->ended || stream->active != stream->tail))
        result = stream->underrun(4);

    if (result < 0 && result != -5) {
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

    {
        InterruptGuard guard;

        rx_audio.enabled = false;
        reg(channel + 16) = (reg(channel + 16) & ~((1u << 14) | (1u << 15))) | (1u << 18);
    } // Halt, finish any in-flight bus transfer; no further IRQ buffer access.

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

    if ((reg(channel + 16) & (1u << 17)) || (reg(dma_base + 0x1c) & 4))
        return -4; // owned stays true: resident refuses to park/reuse app RAM.

    reg(channel + 16) = 0;
    reg(channel) = reg(channel + 4) = reg(channel + 8) = reg(channel + 12) = 0;
    reg(dma_base + 8) = 4;
    reg(dma_base + 0x10) = 4;
    asm volatile("dsb" ::: "memory");

    // Preserve RX mux changes made by the service callback while playing.

    reg(0x4004311c) = (reg(0x4004311c) & ~mux_mask) | previous_mux;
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

int32_t audio_pcm_rx(int16_t *samples, AudioPcmFill fill, void *cookie, AudioService service) noexcept {
    const uintptr_t address = reinterpret_cast<uintptr_t>(samples);

    if (owned || !fill || !service || !(reg(0xe000e100) & 4) || (address & 3) ||
        address < audio_begin || address > audio_end - AudioPcmSamples * sizeof(int16_t))
        return -1;

    if (stopped())
        return 1;

    queue.cookie = cookie;
    queue.service = service;
    rx_audio.fill = fill;
    rx_audio.pcm.reset(samples);

    // Start DMA with silence. PCM playback begins only when 640 real samples
    // have been published; empty AMBE input never fills the ring with zeros.

    const int32_t result = play(reinterpret_cast<uint32_t *>(samples), AudioPcmSamples / 2, &queue, true);

    if (!owned) {
        rx_audio.pcm.reset(nullptr);
        rx_audio.fill = nullptr;
        queue.service = nullptr;
        queue.cookie = nullptr;

        for (unsigned i = 0; i < AudioPcmSamples; ++i)
            samples[i] = 0;

        for (auto &buffer : rx_audio.samples)
            for (auto &sample : buffer)
                sample = 0;
    }

    return result;
}

void audio_pcm_reset() noexcept {
    InterruptGuard guard;

    if (rx_audio.enabled)
        rx_audio.clear();
}

__attribute__((section(".rx_copy"), noinline)) void audio_dma_irq() noexcept {
    if (!rx_audio.enabled)
        return;

    const uint32_t error = reg(dma_base + 0x18) & 4;
    const uint32_t complete = reg(dma_base + 0x14) & 4;

    if (error) {
        reg(dma_base + 0x10) = 4;
        rx_audio.error = -2;
    }

    if (complete) {
        reg(dma_base + 8) = 4;

        const uint32_t next = reg(channel + 8) & ~3u;
        const uint32_t base = reinterpret_cast<uint32_t>(rx_audio.descriptors);
        const uint32_t now = ticks();
        auto          &metrics = core_link().audio_metrics;
        const uint32_t gap_us = (now - rx_audio.last_irq) / 200;

        ++metrics[0];

        if (gap_us > metrics[3])
            metrics[3] = gap_us;

        // As in Mayhem, next LLI identifies the completed ping-pong buffer.
        // A whole two-buffer lap is ambiguous: mute instead of replaying PCM.

        if ((next != base && next != base + sizeof(Descriptor)) ||
            now - rx_audio.last_irq >= 2u * RxAudio::Words * (200000000u / 24000u)) {
            rx_audio.error = -8;
        } else if (!rx_audio.error) {
            const unsigned index = (next - base) / sizeof(Descriptor);

            rx_audio.consume(index);
            asm volatile("dmb" ::: "memory");
        }

        rx_audio.last_irq = now;
    }

    if (rx_audio.error) {
        reg(i2s) |= 1u << 15;
        reg(channel + 16) &= ~((1u << 14) | (1u << 15));
        rx_audio.enabled = false;
    }
}

}
