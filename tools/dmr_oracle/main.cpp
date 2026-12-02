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

int32_t live_entry(const portaos::DspContext *) {
    return live_rx_test();
}

void payload_test() {
    asm volatile("cpsid i" ::: "memory");
    *reinterpret_cast<volatile uint32_t *>(0xe000e100) = 2;
    *reinterpret_cast<volatile uint32_t *>(0xe000ed10) = 0;

    for (unsigned pass = 0; pass < 2; ++pass) {
        uint32_t control, psp, msp, after_control, after_psp, after_msp;

        for (auto &byte : payload_stack)
            byte = 0xa5;

        asm volatile("mrs %0, control\n mrs %1, psp\n mrs %2, msp" : "=r"(control), "=r"(psp), "=r"(msp));

        const int32_t result = portaos::dsp_call(reinterpret_cast<uint32_t>(live_entry), reinterpret_cast<uint32_t>(payload_stack + sizeof(payload_stack)), nullptr);

        asm volatile("mrs %0, control\n mrs %1, psp\n mrs %2, msp" : "=r"(after_control), "=r"(after_psp), "=r"(after_msp));

        for (unsigned j = 0; j < 64; ++j)
            if (payload_stack[j] != 0xa5)
                quit(9);

        if (result || control != after_control || psp != after_psp || msp != after_msp)
            quit(result ? result : 2);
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
