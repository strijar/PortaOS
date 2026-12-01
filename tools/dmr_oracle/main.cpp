#include "decoder.hpp"
#include "ambe_fec.h"
#include "apps/dmr_voice/frames.hpp"
#include "apps/dmr_voice/speech.hpp"
#include <cstdint>
#include "system/dsp_abi.hpp"

#ifdef PORTAOS_ORACLE_PAYLOAD
int                audio_hw_test();
int                pipeline_test();
extern "C" int32_t dsp_entry(const portaos::DspContext *);
extern "C" int32_t portaos_app_call(uint32_t, uint32_t, const portaos::DspContext *);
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
bool     stopped, cancel_stream, cancel_iq;
unsigned stop_checks;
uint32_t frames, checksum;

bool stop_requested() {
    if (cancel_iq && ++stop_checks >= 400)
        stopped = true;
    return stopped;
}

void publish(uint32_t count, uint32_t hash) {
    frames = count;
    checksum = hash;
}

int32_t audio_play(const uint32_t *samples, uint32_t count) {
    if (count != 2403 || samples[count - 1] != 0)
        quit(4);

    for (unsigned i = 0; i < count; ++i)
        if (uint16_t(samples[i]) != uint16_t(samples[i] >> 16))
            quit(5);

    call(4, "Reference tone packed stereo OK\n");
    return 0;
}

int32_t audio_stream(uint32_t *buffers, portaos::AudioFill fill, void *cookie, portaos::AudioService service) {
    if (service) {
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
        const int count = fill(cookie, buffers, portaos::AudioBlockWords);

        if (count < 0 || count > int(portaos::AudioBlockWords))
            quit(7);

        if (!count)
            break;

        for (int i = 0; i < count; ++i) {
            if (uint16_t(buffers[i]) != uint16_t(buffers[i] >> 16))
                quit(8);

            for (unsigned byte = 0; byte < 4; ++byte)
                hash = (hash ^ uint8_t(buffers[i] >> (8 * byte))) * 16777619;
        }

        words += count;

        if (cancel_stream && words >= 2880) {
            stopped = true;
            return 1;
        }
    }

    if (words != 86400 || hash != 0x2e009add)
        quit(9);

    return 0;
}

void payload_test() {
    // Same enabled-but-masked IRQ1 contract as the M4 resident.
    asm volatile("cpsid i" ::: "memory");
    *reinterpret_cast<volatile uint32_t *>(0xe000e100) = 2;
    *reinterpret_cast<volatile uint32_t *>(0xe000ed10) = 0; // SEVONPEND off.

    for (unsigned pass = 0; pass < 7; ++pass) {
        const portaos::DspContext context { 2, sizeof(portaos::DspContext), pass + 1, stop_requested, publish, audio_play, audio_stream };
        uint32_t                  control, psp, msp, after_control, after_psp, after_msp;

        cancel_stream = pass == 3;
        cancel_iq = pass == 5;
        stop_checks = 0;
        stopped = pass == 1; // Cancel before decoding, then run again.
        frames = checksum = 0;
        for (auto &byte : payload_stack)
            byte = 0xa5;
        *reinterpret_cast<volatile uint32_t *>(0xe000e280) = 2;
        asm volatile("dsb\n sev\n wfe" ::: "memory"); // Drain old CPU event.
        asm volatile("mrs %0, control\n mrs %1, psp\n mrs %2, msp" : "=r"(control), "=r"(psp), "=r"(msp));

        const int32_t result = portaos_app_call(reinterpret_cast<uint32_t>(dsp_entry), reinterpret_cast<uint32_t>(payload_stack + sizeof(payload_stack)), &context);

        asm volatile("mrs %0, control\n mrs %1, psp\n mrs %2, msp" : "=r"(after_control), "=r"(after_psp), "=r"(after_msp));

        for (unsigned j = 0; j < 64; ++j)
            if (payload_stack[j] != 0xa5)
                quit(9);

        if (result || control != after_control || psp != after_psp || msp != after_msp)
            quit(2);

        if ((pass == 1 || pass == 5) ? frames != 0 : pass == 3 ? frames != 6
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

    const int pipeline_result = pipeline_test();
    if (pipeline_result)
        quit(pipeline_result);
    call(4, "IQ8 pipeline PCM/lifecycle OK\n");

    const int audio_result = audio_hw_test();

    if (audio_result)
        quit(audio_result);

    call(4, "Audio FIFO/codec restart, streaming/end/underrun/late-link/error/cancel/service/flush OK\n");
#endif

    quit(0);
}
