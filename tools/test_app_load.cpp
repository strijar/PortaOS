#include "storage/app_load.hpp"
#include <array>
#include <vector>
#include <fstream>
#include <iterator>
#include <cassert>
#include <cstring>
#include <algorithm>
#include <cstdio>

namespace {

struct Fixture {
    std::vector<uint8_t>                      file;
    std::array<uint8_t, 512>                  boot {}, fat {};
    std::array<std::array<uint8_t, 16386>, 5> memory;
    bool                                      fat32 = false, loading = false;
    unsigned                                  mode = 0, maps = 0, data_reads = 0;
};

void put(uint8_t *p, uint32_t value, unsigned width) {
    for (unsigned i = 0; i < width; ++i)
        p[i] = uint8_t(value >> (i * 8));
}

bool sector(void *context, uint32_t sector, uint8_t *out) {
    auto          &f = *static_cast<Fixture *>(context);
    const uint32_t data = f.fat32 ? 601 : 23;

    std::memset(out, 0, 512);
    if (!sector) {
        std::memcpy(out, f.boot.data(), 512);
        return true;
    }
    if (sector == 1) {
        if (f.loading && f.mode == 4)
            return false;
        std::memcpy(out, f.fat.data(), 512);
        return true;
    }
    // Deliberately non-contiguous file clusters: 4, 6, 8, ...
    if (sector >= data + 2 && (sector - data) % 2 == 0) {
        ++f.data_reads;

        const size_t offset = ((sector - data) / 2 - 1) * 512;

        if (f.loading && f.mode == 3 && offset >= 512)
            return false;
        if (offset < f.file.size())
            std::memcpy(out, f.file.data() + offset, std::min(size_t(512), f.file.size() - offset));
    }
    return true;
}

uint8_t *map(void *context, uint32_t address, uint32_t size) {
    auto          &f = *static_cast<Fixture *>(context);
    const uint32_t addresses[] = { 0x20008000, 0x2000a000, 0x2000c000, 0x10000000, 0x10080000 };

    ++f.maps;
    if (!f.loading) {
        f.loading = true;
        if (f.mode == 1)
            f.file[56] ^= 4; // Changed destination in metadata.
        if (f.mode == 2)
            f.file.back() ^= 1; // Payload changes after successful validation.
    }
    if (f.mode == 5 && f.maps == 2)
        return nullptr;
    for (unsigned i = 0; i < 5; ++i) {
        if (address == addresses[i]) {
            assert(size <= 16384);
            return f.memory[i].data() + 1;
        }
    }
    assert(false);
    return nullptr;
}
}

int main(int argc, char **argv) {
    assert(argc == 2 || argc == 3);

    const bool verify = argc == 2;

    std::ifstream              input(argv[1], std::ios::binary);
    const std::vector<uint8_t> original { std::istreambuf_iterator<char>(input), {} };

    assert(original.size() > 512 && original.size() < 4096);

    for (bool fat32 : { false, true }) {
        for (unsigned mode = 0; mode < 8; ++mode) {
            if (!verify && mode != 0 && mode != 3 && mode != 5 && mode != 7)
                continue;

            Fixture f;

            f.file = original;
            f.fat32 = fat32;
            f.mode = mode;
            for (auto &bank : f.memory)
                bank.fill(0xa5);
            if (mode == 6)
                f.file.back() ^= 1; // Failure during first pass must not call map.
            f.boot[0] = 0xeb;
            f.boot[510] = 0x55;
            f.boot[511] = 0xaa;
            put(f.boot.data() + 11, 512, 2);
            f.boot[13] = f.boot[16] = 1;
            put(f.boot.data() + 14, 1, 2);
            put(f.boot.data() + 32, fat32 ? 70000 : 5000, 4);
            if (fat32) {
                put(f.boot.data() + 36, 600, 4);
                put(f.boot.data() + 44, 2, 4);
            } else {
                put(f.boot.data() + 17, 32, 2);
                put(f.boot.data() + 22, 20, 2);
            }

            const unsigned clusters = (f.file.size() + 511) / 512;

            for (unsigned i = 0; i < clusters; ++i) {
                const unsigned cluster = 4 + 2 * i;

                put(f.fat.data() + cluster * (fat32 ? 4 : 2), i + 1 == clusters ? (fat32 ? 0x0fffffff : 0xffff) : cluster + 2, fat32 ? 4 : 2);
            }

            portaos::Fat        volume(sector, &f, fat32 ? 70000 : 5000);
            portaos::Fat::Entry entry;
            portaos::app::Image image;

            entry.cluster = 4;
            entry.size = f.file.size();
            assert(volume.mount());

            const uint8_t different_build[20] { 1 };
            const auto    result = portaos::app::load(volume, entry, 0x20008000, map, &f, image, mode == 7 ? different_build : nullptr, verify);
            using Error = portaos::app::Error;
            const Error expected[] = { Error::None, Error::Changed, Error::Checksum, Error::Io, Error::Io, Error::Range, Error::Checksum, Error::Layout };

            assert(result == expected[mode]);
            if (!mode) {
                std::fprintf(stderr, "app %zu B: %u data reads, expected %u (selected passes)\n", original.size(), f.data_reads, (verify ? 2 : 1) * clusters);
                assert(f.data_reads == (verify ? 2 : 1) * clusters);
                assert(image.count == 3 || image.count == 5);
                assert(image.dsp_entry == (image.count == 5 ? 0x10000001u : 0));
                for (unsigned i = 0; i < image.count; ++i) {
                    const auto &s = image.segments[i];
                    const auto *memory = f.memory[i].data() + 1;

                    assert(!std::memcmp(memory, original.data() + s.offset, s.file_size));
                    assert(std::all_of(memory + s.file_size, memory + s.memory_size, [](uint8_t value) { return !value; }));
                }
            } else {
                assert(!image.count && !image.entry);
                // BSS-only bank stays untouched even after partial payload writes.
                assert(f.memory[2][1] == 0xa5);
            }
            if (mode == 1 || mode >= 4)
                for (auto &bank : f.memory)
                    assert(std::all_of(bank.begin(), bank.end(), [](uint8_t v) { return v == 0xa5; }));
            if (mode >= 6)
                assert(!f.maps);
            for (auto &bank : f.memory)
                assert(bank.front() == 0xa5 && bank.back() == 0xa5);

            uint8_t byte;
            size_t  count;

            assert(!volume.read(&byte, 1, count));
        }
    }
}
