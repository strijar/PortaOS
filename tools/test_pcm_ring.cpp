#include "platform/lpc4320/pcm_ring.hpp"
#include <cassert>
#include <cstdint>

namespace {

int16_t input(unsigned index) {
    return int16_t((index * 7919u) & 0xffffu);
}

void fill(portaos::PcmRing &ring, unsigned first) {
    auto *frame = ring.write_frame();

    assert(frame);

    for (unsigned i = 0; i < portaos::AudioPcmFrame; ++i)
        frame[i] = input(first + i);

    ring.commit();
}

}

int main() {
    int16_t          storage[portaos::AudioPcmSamples];
    portaos::PcmRing ring;

    ring.reset(storage);

    // Empty and partial prebuffers do not start playback or report underrun.
    for (unsigned frame = 0; frame < 3; ++frame) {
        fill(ring, frame * 160);

        for (unsigned i = 0; i < 96; ++i)
            assert(ring.sample24k() == 0);
    }

    assert(!ring.underruns());

    // An IRQ between writing and publishing must not see the fourth frame.
    auto *pending = ring.write_frame();

    for (unsigned i = 0; i < 160; ++i) {
        pending[i] = input(480 + i);
        assert(ring.sample24k() == 0);
    }

    ring.commit();
    assert(!ring.write_frame());

    // Finish the partial interpolation phase before the full ring can start.
    assert(ring.sample24k() == 0);
    assert(ring.sample24k() == 0);

    unsigned produced = 640;
    int32_t  previous = 0;

    // Refill every 20 ms, crossing ring and 32-word DMA boundaries repeatedly.
    for (unsigned sample = 0; sample < 6400; ++sample) {
        const int32_t next = input(sample);

        for (int32_t phase = 1; phase <= 3; ++phase)
            assert(ring.sample24k() == previous + (next - previous) * phase / 3);

        previous = next;

        if ((sample + 1) % 160 == 0 && produced < 6400) {
            fill(ring, produced);
            produced += 160;
        }
    }

    assert(!ring.underruns());

    for (int32_t phase = 1; phase <= 3; ++phase)
        assert(ring.sample24k() == previous + (0 - previous) * phase / 3);

    assert(ring.underruns() == 1);

    for (unsigned i = 0; i < 300; ++i)
        assert(ring.sample24k() == 0);

    assert(ring.underruns() == 1);

    // Rebuffer and flush reset both PCM and the interpolation tail.
    for (unsigned frame = 0; frame < 3; ++frame)
        fill(ring, frame * 160);

    for (unsigned i = 0; i < 96; ++i)
        assert(ring.sample24k() == 0);

    fill(ring, 480);

    for (unsigned i = 0; i < 32; ++i)
        ring.sample24k();

    ring.reset(storage);

    for (unsigned i = 0; i < 96; ++i)
        assert(ring.sample24k() == 0);

    assert(!ring.underruns());
}
