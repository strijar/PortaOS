#include "apps/dmr_voice/frontend.hpp"
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "fixture_paths.hpp"

#ifdef REFERENCE

#include "dsp_decimate.hpp"
#include "dsp_fir_taps.hpp"

namespace {

alignas(8) uint8_t arena[1024];
size_t used;

}

[[noreturn]] void quit(unsigned code) {
    uint32_t          args[] = { 0x20026, code };
    register uint32_t r0 asm("r0") = 0x20;
    register void    *r1 asm("r1") = args;

    asm volatile("bkpt 0xab" : "+r"(r0) : "r"(r1) : "memory");
    for (;;) {
    }
}

void *operator new(size_t size) {
    const size_t aligned = (size + 7) & ~size_t(7);

    if (aligned > sizeof(arena) - used)
        quit(10);

    void *result = arena + used;

    used += aligned;
    return result;
}

void *operator new[](size_t size) {
    return ::operator new(size);
}
void operator delete(void *) noexcept {
}
void operator delete[](void *) noexcept {
}
void operator delete(void *, size_t) noexcept {
}
void operator delete[](void *, size_t) noexcept {
}

#else

[[noreturn]] void quit(unsigned code) {
    std::exit(code);
}

#endif

namespace {

using portaos::dmr::IQ8;
using portaos::dmr::IQ16;

alignas(4) IQ8 input[2048];
uint32_t random_state = 1;

int8_t random_sample() {
    random_state ^= random_state << 13;
    random_state ^= random_state >> 17;
    random_state ^= random_state << 5;
    return int8_t(random_state);
}

#ifdef REFERENCE

intptr_t file_call(unsigned operation, const uintptr_t *args) {
    register unsigned         r0 asm("r0") = operation;
    register const uintptr_t *r1 asm("r1") = args;

    asm volatile("bkpt 0xab" : "+r"(r0) : "r"(r1) : "memory");
    return intptr_t(r0);
}

#endif

uintptr_t open_input(unsigned index) {

#ifdef REFERENCE

    const uintptr_t args[] = { uintptr_t(fixture_paths[index]), 1, std::strlen(fixture_paths[index]) };
    const intptr_t  handle = file_call(1, args);

    if (handle < 0)
        quit(30);
    return uintptr_t(handle);

#else

    auto *handle = std::fopen(fixture_paths[index], "rb");

    if (!handle)
        quit(30);
    return uintptr_t(handle);

#endif

}

bool read_input(uintptr_t handle) {

#ifdef REFERENCE

    const uintptr_t args[] = { handle, uintptr_t(input), sizeof(input) };
    const intptr_t  remainder = file_call(6, args);

    if (remainder != 0 && remainder != sizeof(input))
        quit(31);
    return remainder == 0;

#else

    const size_t count = std::fread(input, 1, sizeof(input), reinterpret_cast<FILE *>(handle));

    if (std::ferror(reinterpret_cast<FILE *>(handle)) || (count != 0 && count != sizeof(input)))
        quit(31);
    return count != 0;

#endif

}

void close_input(uintptr_t handle) {

#ifdef REFERENCE

    if (file_call(2, &handle))
        quit(32);

#else

    if (std::fclose(reinterpret_cast<FILE *>(handle)))
        quit(32);

#endif

}

void print_hash(uint32_t hash) {
    char text[10] = {};

    for (unsigned j = 0; j < 8; ++j)
        text[j] = "0123456789abcdef"[(hash >> (28 - j * 4)) & 15];

    text[8] = '\n';

#ifdef REFERENCE

    register uint32_t    r0 asm("r0") = 4;
    register const char *r1 asm("r1") = text;

    asm volatile("bkpt 0xab" : "+r"(r0) : "r"(r1) : "memory");

#else

    std::fputs(text, stdout);

#endif

}

}

int main() {
    uint32_t               previous[5] {};
    portaos::dmr::Frontend port;

    for (unsigned pass = 0; pass < 12; ++pass) {
        const unsigned mode = pass < 10 ? pass % 5 : pass - 5;
        uint32_t       hash = 2166136261;

        random_state = 1;
        port.reset();

#ifdef REFERENCE

        used = 0;

        dsp::decimate::FIRC8xR16x24FS4Decim8 first;
        dsp::decimate::FIRC16xR16x32Decim8   second;
        dsp::decimate::FIRAndDecimateComplex channel;
        constexpr std::array<int16_t, 32>    taps {
               {-65, -202, -151, 217, 540, 131, -857, -1050, 504, 2253, 1206, -2807, -4874, 725, 13200, 23858, 23858, 13200, 725, -4874, -2807, 1206, 2253, 504, -1050, -857, 131, 540, 217, -151, -202, -65}
        };
        alignas(4) complex16_t intermediate[256];
        alignas(4) complex8_t reference_input[2048];

        first.configure(taps_16k0_decim_0.taps);
        second.configure(taps_16k0_decim_1.taps);
        channel.configure(taps, 2);

#endif

        const uintptr_t handle = mode >= 5 ? open_input(mode - 5) : 0;

#ifndef REFERENCE

        FILE *output = mode >= 5 ? std::fopen(output_paths[mode - 5], "wb") : nullptr;

        if (mode >= 5 && !output)
            quit(33);

#endif

        for (unsigned block = 0; mode < 5 ? block < 16 : read_input(handle); ++block) {
            if (mode < 5)
                for (unsigned j = 0; j < 2048; ++j) {
                    input[j] = mode == 0 ? IQ8 { 0, 0 } : mode == 1 ? IQ8 { random_sample(), random_sample() }
                                                      : mode == 2   ? IQ8 { -128, 127 }
                                                      : mode == 3   ? IQ8 { int8_t(j % 4 < 2 ? -128 : 127), int8_t(j % 4 % 2 ? -128 : 127) }
                                                                    : IQ8 { int8_t(block == 0 && j == 0 ? 127 : 0), 0 };
                }

#ifdef REFERENCE

            std::memcpy(reference_input, input, sizeof(input));

            const buffer_c16_t target { intermediate, 256 };
            const auto         a = first.execute({ reference_input, 2048, 2457600 }, target);
            const auto         b = second.execute(a, target);
            const auto         c = channel.execute(b, target);

            if (c.count != 16 || c.sampling_rate != 19200)
                quit(11);

#endif

            for (unsigned j = 0; j < 16; ++j) {
                const IQ16 value = port.process(input + j * 128);

#ifdef REFERENCE

                if (value.i != intermediate[j].real() || value.q != intermediate[j].imag())
                    quit(12 + mode);

#endif

#ifndef REFERENCE

                if (output) {
                    const float iq[] = { float(value.i), float(value.q) };

                    if (std::fwrite(iq, sizeof(iq), 1, output) != 1)
                        quit(34);
                }

#endif

                const uint32_t packed = uint16_t(value.i) | (uint32_t(uint16_t(value.q)) << 16);

                for (unsigned byte = 0; byte < 4; ++byte)
                    hash = (hash ^ uint8_t(packed >> (byte * 8))) * 16777619;
            }
        }

        if (mode >= 5)
            close_input(handle);

#ifndef REFERENCE

        if (output && std::fclose(output))
            quit(35);

#endif

        if (pass < 5)
            previous[mode] = hash;
        else if (pass < 10 && previous[mode] != hash)
            quit(20);

        print_hash(hash);
    }

#ifdef REFERENCE

    quit(0);

#endif

}
