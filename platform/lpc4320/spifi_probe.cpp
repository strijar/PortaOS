#include "spifi_probe.hpp"

namespace {

// All instructions and literal pools stay in SRAM, including the shared loop.

__attribute__((section(".ramfunc"), noinline)) uint32_t read_window(uintptr_t base, uint32_t &cycles) noexcept {
    auto *const window = reinterpret_cast<volatile const uint32_t *>(base);
    auto       &counter = *reinterpret_cast<volatile const uint32_t *>(0xe0001004);
    uint32_t    hash = 2166136261u;

    // Warm the 64-byte working set before measuring repeated loads.

    for (unsigned i = 0; i < 16; ++i)
        (void) window[i];

    asm volatile("dsb\n isb" ::: "memory");

    const uint32_t start = counter;

    for (unsigned i = 0; i < 4096; ++i)
        hash = (hash ^ window[i & 15]) * 16777619u;

    asm volatile("dsb\n isb" ::: "memory");
    cycles = counter - start;
    return hash;
}

}

namespace portaos {

__attribute__((section(".ramfunc"), noinline)) void spifi_probe(SpifiProbe &result) noexcept {
    result.limit = *reinterpret_cast<volatile const uint32_t *>(0x40003010);
    result.control = *reinterpret_cast<volatile const uint32_t *>(0x40003000);
    result.command = *reinterpret_cast<volatile const uint32_t *>(0x40003018);
    result.cached_hash = read_window(0x14000000, result.cached_cycles);
    result.uncached_hash = read_window(0x80000000, result.uncached_cycles);
}

}
