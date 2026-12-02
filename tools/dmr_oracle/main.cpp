#include "decoder.hpp"
#include "ambe_fec.h"
#include "apps/dmr_voice/frames.hpp"
#include "apps/dmr_voice/speech.hpp"
#include <cstdint>
#include "system/dsp_abi.hpp"
#include "platform/lpc4320/dispatch_m4.hpp"
#include "platform/lpc4320/platform.hpp"

#ifdef PORTAOS_ORACLE_PAYLOAD
int                audio_hw_test();
int                pipeline_test();
int                live_rx_test();
extern "C" int32_t dsp_entry(const portaos::DspContext *);
extern "C" int32_t portaos_app_call(uint32_t, uint32_t, const portaos::DspContext *);
#endif

#ifdef PORTAOS_ORACLE_PAYLOAD
extern "C" void   SysTick_Handler() noexcept;
extern "C" void   M0APP_IRQHandler() noexcept;
volatile unsigned tick_irqs, mailbox_irqs;

extern "C" void Oracle_SysTick_Handler() {
    ++tick_irqs;
    SysTick_Handler();
}

extern "C" void Oracle_M0APP_IRQHandler() {
    ++mailbox_irqs;
    M0APP_IRQHandler();
}
#endif

namespace {

void call(unsigned operation, const void *argument) {
    register unsigned    r0 asm("r0") = operation;
    register const void *r1 asm("r1") = argument;

    asm volatile("bkpt 0xab" : "+r"(r0), "+r"(r1)::"memory");
}

[[noreturn]] void quit(unsigned code) {
    const uint32_t args[] = { 0x20026, code };

    call(0x20, args);

    for (;;)
        asm volatile("wfi");
}

#ifdef PORTAOS_ORACLE_PAYLOAD
alignas(8) uint8_t payload_stack[8192];
bool     stopped, cancel_stream, cancel_iq, cancel_half_frame, cancel_tone;
unsigned stop_checks, stream_calls;
uint32_t frames, checksum;

int32_t interrupt_entry(const portaos::DspContext *) {
    uint32_t mask, control;

    asm volatile("mrs %0, primask\n mrs %1, control" : "=r"(mask), "=r"(control));

    if (mask || !(control & 2))
        return 210;

    const unsigned before = mailbox_irqs;

    portaos::reg(0x40043400) = 1;
    *reinterpret_cast<volatile uint32_t *>(0xe000e200) = 2;
    asm volatile("dsb\n isb" ::: "memory");

    if (mailbox_irqs != before + 1 || portaos::reg(0x40043400))
        return 211;

    const unsigned ticks = tick_irqs;

    *reinterpret_cast<volatile uint32_t *>(0xe000e014) = 9999;
    *reinterpret_cast<volatile uint32_t *>(0xe000e018) = 0;
    *reinterpret_cast<volatile uint32_t *>(0xe000e010) = 7;

    for (unsigned i = 0; i < 1000000 && tick_irqs == ticks; ++i)
        asm volatile("nop");

    *reinterpret_cast<volatile uint32_t *>(0xe000e010) = 0;
    *reinterpret_cast<volatile uint32_t *>(0xe000ed04) = 1u << 25;

    return tick_irqs != ticks ? 0 : 212;
}

int32_t audio_entry(const portaos::DspContext *) {
    return audio_hw_test();
}

int32_t pipeline_entry(const portaos::DspContext *) {
    const int result = pipeline_test();

    return result ? result : live_rx_test();
}

bool stop_requested() {
    if (cancel_iq && ++stop_checks >= 400)
        stopped = true;

    return stopped;
}

void publish(uint32_t count, uint32_t hash) {
    frames = count;
    checksum = hash;
}

int32_t audio_play(const uint32_t *, uint32_t) {
    quit(4); // The payload must not allocate a full one-shot tone any more.
}

int32_t audio_stream(uint32_t *buffers, portaos::AudioFill fill, void *cookie, portaos::AudioService service) {
    const unsigned stream = stream_calls++;

    if (service) {
        if (stream != 1)
            quit(10);

        // Payload callback contract. Real DMA flush is tested in audio_hw.cpp.

        for (unsigned block = 0; block < 3; ++block) {
            if (service(cookie) || fill(cookie, buffers + block * portaos::AudioStrideWords, portaos::AudioBlockWords) != int32_t(portaos::AudioBlockWords) || service(cookie))
                quit(10);
        }

        unsigned polls = 0;
        int      action;

        while ((action = service(cookie)) == 0)
            if (++polls > 10)
                quit(10);

        if (action != portaos::AudioFlush)
            quit(10);

        for (unsigned i = 0; i < portaos::AudioBufferWords; ++i)
            buffers[i] = 0;

        return portaos::AudioFlush;
    }

    uint32_t hash = 2166136261, words = 0;

    for (;;) {
        for (unsigned i = portaos::AudioBlockWords; i < portaos::AudioBufferWords; ++i)
            buffers[i] = 0x5a5a1234;

        const int count = fill(cookie, buffers, portaos::AudioBlockWords);

        if (count != 0 && count != int(portaos::AudioBlockWords))
            quit(7);

        for (unsigned i = portaos::AudioBlockWords; i < portaos::AudioBufferWords; ++i)
            if (buffers[i] != 0x5a5a1234)
                quit(7); // A small slot must never receive a whole tone/frame.

        if (!count)
            break;

        for (int i = 0; i < count; ++i) {
            if (uint16_t(buffers[i]) != uint16_t(buffers[i] >> 16))
                quit(8);

            for (unsigned byte = 0; byte < 4; ++byte)
                hash = (hash ^ uint8_t(buffers[i] >> (8 * byte))) * 16777619;
        }

        words += count;

        if ((stream == 0 && cancel_tone) || (stream == 2 &&
                                             ((cancel_stream && words >= 2880) || cancel_half_frame))) {
            stopped = true;
            return 1;
        }
    }

    if (stream == 0) {
        if (words != 2640 || hash != 0x064f6189)
            quit(5);

        call(4, "Reference tone packed stereo OK\n");
    } else if (stream != 2 || words != 85680 || hash != 0xd6e299dd)
        quit(9);

    return 0;
}

void payload_test() {
    // Idle resident masks IRQ1; dsp_call enables IRQs for the payload.
    asm volatile("cpsid i" ::: "memory");
    *reinterpret_cast<volatile uint32_t *>(0xe000e100) = 2;
    *reinterpret_cast<volatile uint32_t *>(0xe000ed10) = 0; // SEVONPEND off.

    for (unsigned pass = 0; pass < 11; ++pass) {
        const portaos::DspContext context { 2, sizeof(portaos::DspContext), pass + 1, stop_requested, publish, audio_play, audio_stream };
        uint32_t                  control, psp, msp, after_control, after_psp, after_msp;

        cancel_stream = pass == 3;
        cancel_iq = pass == 5;
        cancel_half_frame = pass == 7;
        cancel_tone = pass == 9;
        stop_checks = stream_calls = 0;
        stopped = pass == 1; // Cancel before decoding, then run again.
        frames = checksum = 0;

        for (auto &byte : payload_stack)
            byte = 0xa5;

        *reinterpret_cast<volatile uint32_t *>(0xe000e280) = 2;
        asm volatile("dsb\n sev\n wfe" ::: "memory"); // Drain old CPU event.
        asm volatile("mrs %0, control\n mrs %1, psp\n mrs %2, msp" : "=r"(control), "=r"(psp), "=r"(msp));

        const int32_t result = portaos::dsp_call(reinterpret_cast<uint32_t>(dsp_entry), reinterpret_cast<uint32_t>(payload_stack + sizeof(payload_stack)), &context);

        asm volatile("mrs %0, control\n mrs %1, psp\n mrs %2, msp" : "=r"(after_control), "=r"(after_psp), "=r"(after_msp));

        for (unsigned j = 0; j < 64; ++j)
            if (payload_stack[j] != 0xa5)
                quit(9);

        if (result || control != after_control || psp != after_psp || msp != after_msp)
            quit(2);

        if ((pass == 1 || pass == 5 || pass == 9) ? frames != 0 : pass == 7 ? frames != 1
                                                              : pass == 3   ? frames != 6
                                                                            : (frames != 178 || checksum != 0x808b18a7))
            quit(3);
    }

    call(4, "M4 payload: start, stop, cancel, restart and PSP return OK\n");
}

#endif

}

extern "C" int main() {
    constexpr char hex[] = "0123456789abcdef";
    int16_t        pcm[160];
    uint8_t        codec[7];
    char           line[642];

    // Two resets expose stale state; both sequences must match the golden PCM.
    for (unsigned pass = 0; pass < 2; ++pass) {
        dmr_vocoder::reset();

        for (const auto &frame : dmr_frames) {
            if (dmr_ambe_decode(frame, codec) != 0)
                quit(1);

            dmr_vocoder::decode(codec, pcm);

            for (unsigned i = 0; i < 320; ++i) {
                const uint8_t byte = uint16_t(pcm[i / 2]) >> (8 * (i % 2));

                line[2 * i] = hex[byte >> 4];
                line[2 * i + 1] = hex[byte & 15];
            }

            line[640] = '\n';
            line[641] = 0;
            call(4, line);
        }
    }

    dmr_vocoder::reset();

    for (const auto &frame : speech_frames) {
        dmr_vocoder::decode(frame, pcm);
        call(4, "S");

        for (unsigned i = 0; i < 320; ++i) {
            const uint8_t byte = uint16_t(pcm[i / 2]) >> (8 * (i % 2));

            line[2 * i] = hex[byte >> 4];
            line[2 * i + 1] = hex[byte & 15];
        }

        line[640] = '\n';
        line[641] = 0;
        call(4, line);
    }

#ifdef PORTAOS_ORACLE_PAYLOAD
    payload_test();

    for (auto &byte : payload_stack)
        byte = 0xa5;

    const int pipeline_result = portaos_app_call(reinterpret_cast<uint32_t>(pipeline_entry), reinterpret_cast<uint32_t>(payload_stack + sizeof(payload_stack)), nullptr);

    if (pipeline_result)
        quit(pipeline_result);

    for (unsigned j = 0; j < 64; ++j)
        if (payload_stack[j] != 0xa5)
            quit(108);

    call(4, "IQ8 pipeline PCM/lifecycle OK\n");

    for (unsigned pass = 0; pass < 3; ++pass) {
        const int irq_result = portaos::dsp_call(reinterpret_cast<uint32_t>(interrupt_entry), reinterpret_cast<uint32_t>(payload_stack + sizeof(payload_stack)), nullptr);
        uint32_t  mask;

        asm volatile("mrs %0, primask" : "=r"(mask));

        if (irq_result || mask != 1)
            quit(irq_result ? irq_result : 213);
    }

    const int audio_result = portaos::dsp_call(reinterpret_cast<uint32_t>(audio_entry), reinterpret_cast<uint32_t>(payload_stack + sizeof(payload_stack)), nullptr);

    if (audio_result)
        quit(audio_result);

    for (unsigned j = 0; j < 64; ++j)
        if (payload_stack[j] != 0xa5)
            quit(214);

    call(4, "Resident IRQ1/SysTick, unmasked payload and masked park OK\n");
    call(4, "Audio FIFO/codec restart, streaming/end/underrun/late-link/error/cancel/service/flush OK\n");
#endif

    quit(0);
}
