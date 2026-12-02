#include "system/dsp_abi.hpp"
#include "vocoder/decoder.hpp"
#include "ambe_fec.h"
#include "frames.hpp"
#include "speech.hpp"
#include "pipeline.hpp"
#include "live_rx.hpp"

namespace {

alignas(4) uint32_t audio_samples[portaos::AudioBufferWords];

struct FlushProbe {
    unsigned calls = 0;
};

int32_t fill_quiet(void *, uint32_t *output, uint32_t capacity) noexcept {
    for (unsigned i = 0; i < capacity; ++i)
        output[i] = 0;

    return capacity;
}

int32_t probe_flush(void *cookie) noexcept {
    auto &probe = *static_cast<FlushProbe *>(cookie);

    // Six service calls surround prefill; flush after DMA has started polling.

    return ++probe.calls >= 10 ? portaos::AudioFlush : 0;
}

struct Speech {
    const portaos::DspContext *context;
    unsigned                   frame = 0;
    uint32_t                   checksum = 2166136261;
    int32_t                    previous = 0;
    int16_t                    pcm[160] {};
    unsigned                   position = 160;
    bool                       ended = false;
};

int32_t fill_speech(void *cookie, uint32_t *output, uint32_t capacity) noexcept {
    auto    &speech = *static_cast<Speech *>(cookie);
    unsigned count = 0;

    if (capacity % 3)
        return -1;

    while (capacity - count >= 3 && !speech.ended) {
        if (speech.context->stop_requested())
            return 0;

        if (speech.position == 160 && speech.frame < SpeechFrameCount) {
            dmr_vocoder::decode(speech_frames[speech.frame++], speech.pcm);
            speech.position = 0;
        }

        int32_t next = 0;

        if (speech.position < 160) {
            const int16_t sample = speech.pcm[speech.position++];

            speech.checksum = (speech.checksum ^ uint8_t(sample)) * 16777619;
            speech.checksum = (speech.checksum ^ uint8_t(uint16_t(sample) >> 8)) * 16777619;
            next = int32_t(sample) * 2;

            if (next > 32767)
                next = 32767;

            if (next < -32768)
                next = -32768;
        } else
            speech.ended = true; // Emit the final three-sample ramp exactly once.

        for (int phase = 1; phase <= 3; ++phase) {
            const uint16_t packed = int16_t(speech.previous + (next - speech.previous) * phase / 3);

            output[count++] = uint32_t(packed) | (uint32_t(packed) << 16);
        }

        speech.previous = next;
    }

    if (count)
        while (count < capacity)
            output[count++] = 0;

    return count;
}

struct Tone {
    const portaos::DspContext *context;
    unsigned                   position = 0;
};

int32_t fill_tone(void *cookie, uint32_t *output, uint32_t capacity) noexcept {
    auto &tone = *static_cast<Tone *>(cookie);

    if (tone.context->stop_requested() || tone.position == 2403)
        return 0;

    constexpr int16_t wave[24] = { 0, 1060, 2048, 2896, 3547, 3956, 4096, 3956, 3547, 2896, 2048, 1060, 0, -1060, -2048, -2896, -3547, -3956, -4096, -3956, -3547, -2896, -2048, -1060 };

    for (unsigned index = 0; index < capacity; ++index) {
        uint16_t value = 0;

        if (tone.position < 2403) {
            const unsigned position = tone.position++;

            if (position < 2400) {
                const unsigned fade = position < 24 ? position : position >= 2376 ? 2399 - position
                                                                                  : 24;

                value = int16_t(int32_t(wave[position % 24]) * int32_t(fade) / 24);
            }
        }

        output[index] = uint32_t(value) | (uint32_t(value) << 16);
    }

    return capacity;
}

}

extern "C" int32_t dsp_entry(const portaos::DspContext *context) {
    if (!context || context->abi != 2 || context->size != sizeof(*context) ||
        !context->stop_requested || !context->publish || !context->audio_play || !context->audio_stream ||
        ((*reinterpret_cast<volatile uint32_t *>(0xe000ed00) >> 4) & 0xfff) != 0xc24)
        return -1;

    if (context->stop_requested())
        return 0;

    if (context->mode == 1)
        return portaos::dmr::live_rx(context, audio_samples);

    if (context->mode)
        return -1;

    // Generate the reference tone in the same small buffers as speech.
    Tone          tone { context };
    const int32_t tone_result = context->audio_stream(audio_samples, fill_tone, &tone, nullptr);

    if (tone_result)
        return tone_result < 0 ? -10 + tone_result : 0;

    const int iq_result = portaos::dmr::iq_self_test(context->stop_requested);

    if (iq_result)
        return iq_result > 0 ? 0 : -20 + iq_result;

    // Brief silent transfer exercises quiesce/flush before normal speech.
    for (auto &sample : audio_samples)
        sample = 0x77777777;

    FlushProbe    flush_probe;
    const int32_t flush_result = context->audio_stream(audio_samples, fill_quiet, &flush_probe, probe_flush);

    if (flush_result < 0)
        return -10 + flush_result;

    if (flush_result == 1 || context->stop_requested())
        return 0;

    if (flush_result != portaos::AudioFlush)
        return -24;

    for (auto sample : audio_samples)
        if (sample)
            return -24;

    // Keep channel/FEC regression separate from the continuous codec fixture.
    uint32_t checksum = 2166136261;
    int16_t  pcm[160];
    uint8_t  codec[7];

    dmr_vocoder::reset();

    for (const auto &frame : dmr_frames) {
        if (context->stop_requested())
            return 0;

        if (dmr_ambe_decode(frame, codec) != 0)
            return -2;

        dmr_vocoder::decode(codec, pcm);

        for (int16_t sample : pcm) {
            checksum = (checksum ^ uint8_t(sample)) * 16777619;
            checksum = (checksum ^ uint8_t(uint16_t(sample) >> 8)) * 16777619;
        }
    }

    if (checksum != 0x77fd6bad)
        return -3;

    dmr_vocoder::reset();

    Speech        speech { context };
    const int32_t result = context->audio_stream(audio_samples, fill_speech, &speech, nullptr);

    context->publish(speech.frame, speech.checksum);

    if (result < 0)
        return -10 + result;

    if (result == 1 || context->stop_requested())
        return 0;

    return speech.frame == SpeechFrameCount && speech.checksum == 0x808b18a7 ? 0 : -3;
}
