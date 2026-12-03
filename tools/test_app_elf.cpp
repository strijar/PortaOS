#include "storage/app_load.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <vector>

namespace {

using portaos::app::Error;
constexpr uint32_t Note = 1500;

void put(std::vector<uint8_t> &data, size_t offset, uint32_t value, unsigned width = 4) {
    for (unsigned i = 0; i < width; ++i)
        data.at(offset + i) = uint8_t(value >> (8 * i));
}

struct Fixture {
    std::vector<uint8_t>                     file;
    std::array<uint8_t, 20>                  identity {};
    std::map<uint32_t, std::vector<uint8_t>> memory;
    std::vector<unsigned>                    sectors;
    size_t                                   position = 0, fail_at = SIZE_MAX;
    unsigned                                 maps = 0, fail_map = 0;
    bool                                     fat32 = false;
};

Fixture fixture() {
    Fixture f;

    f.file.resize(1800, 0x5a);
    std::fill_n(f.file.begin(), 212, 0);
    std::memcpy(f.file.data(), "\177ELF\1\1\1", 7);
    put(f.file, 16, 2, 2);
    put(f.file, 18, 40, 2);
    put(f.file, 20, 1);
    put(f.file, 24, 0x20008001);
    put(f.file, 28, 52);
    put(f.file, 36, 0x05000200);
    put(f.file, 40, 52, 2);
    put(f.file, 42, 32, 2);
    put(f.file, 44, 5, 2);

    const uint32_t headers[5][8] = {
        { 4, Note, 0,          0,          68,  0,   4, 4 },
        { 1, 256,  0x10000000, 0x10000000, 600, 600, 5, 8 },
        { 1, 864,  0x10080000, 0x10080000, 20,  40,  6, 8 },
        { 1, 896,  0x20008000, 0x20008000, 300, 300, 5, 8 },
        { 1, 1200, 0x2000b000, 0x2000b000, 0,   128, 6, 8 }
    };

    for (unsigned i = 0; i < 5; ++i)
        for (unsigned j = 0; j < 8; ++j)
            put(f.file, 52 + i * 32 + j * 4, headers[i][j]);

    put(f.file, Note, 8);
    put(f.file, Note + 4, 48);
    put(f.file, Note + 8, 1);
    std::memcpy(f.file.data() + Note + 12, "PortaOS\0", 8);
    put(f.file, Note + 20, 1);
    put(f.file, Note + 24, 2);

    for (unsigned i = 0; i < 20; ++i)
        f.file[Note + 28 + i] = f.identity[i] = uint8_t(i + 1);

    put(f.file, Note + 48, 0x2000c000);
    put(f.file, Note + 52, 0x2000e000);
    put(f.file, Note + 56, 0x10000001);
    put(f.file, Note + 60, 0x10088000);
    put(f.file, Note + 64, 0x1008a000);

    return f;
}

bool read(void *context, uint8_t *out, size_t count) {
    auto &f = *static_cast<Fixture *>(context);

    if (f.position + count > std::min(f.file.size(), f.fail_at))
        return false;

    std::memcpy(out, f.file.data() + f.position, count);
    f.position += count;
    return true;
}

uint8_t *map(void *context, uint32_t address, uint32_t size) {
    auto &f = *static_cast<Fixture *>(context);

    if (++f.maps == f.fail_map)
        return nullptr;

    auto &bank = f.memory[address];

    bank.assign(size + 2, 0xa5);
    return bank.data() + 1;
}

void check(Fixture &f, const portaos::app::Image &image, Error error) {
    if (error == Error::None) {
        assert(image.entry & 1);
        assert(image.count && f.maps == image.count);

        for (unsigned i = 0; i < image.count; ++i) {
            const auto &s = image.segments[i];
            const auto &bank = f.memory.at(s.address);

            assert(!std::memcmp(bank.data() + 1, f.file.data() + s.offset, s.file_size));
            assert(std::all_of(bank.begin() + 1 + s.file_size, bank.end() - 1, [](uint8_t v) { return !v; }));
        }
    } else
        assert(!image.count && !image.entry && !image.dsp_entry);

    for (const auto &bank : f.memory)
        assert(bank.second.front() == 0xa5 && bank.second.back() == 0xa5);
}

void run(Fixture f, Error expected, bool before_writes = false) {
    portaos::app::Image image;
    const Error         error = portaos::app::load_elf(read, &f, f.file.size(), 0x20008000, map, &f, image, f.identity.data());

    assert(error == expected);
    check(f, image, error);

    if (before_writes)
        for (const auto &bank : f.memory)
            assert(std::all_of(bank.second.begin(), bank.second.end(), [](uint8_t v) { return v == 0xa5; }));

    if (error == Error::None)
        assert(f.position == f.file.size());
}

bool sector(void *context, uint32_t number, uint8_t *out) {
    auto                &f = *static_cast<Fixture *>(context);
    const uint32_t       width = f.fat32 ? 4 : 2, fat_size = f.fat32 ? 600 : 20;
    const uint32_t       data = f.fat32 ? 601 : 23;
    const uint32_t       clusters = (f.file.size() + 511) / 512;
    std::vector<uint8_t> block(512);

    if (!number) {
        block[0] = 0xeb;
        put(block, 510, 0xaa55, 2);
        put(block, 11, 512, 2);
        block[13] = block[16] = 1;
        put(block, 14, 1, 2);
        put(block, 32, f.fat32 ? 70000 : 5000);

        if (f.fat32) {
            put(block, 36, fat_size);
            put(block, 44, 2);
        } else {
            put(block, 17, 32, 2);
            put(block, 22, fat_size, 2);
        }
    } else if (number <= fat_size) {
        for (unsigned i = 0; i < 512 / width; ++i) {
            const uint32_t cluster = (number - 1) * (512 / width) + i;

            if (cluster >= 4 && !(cluster & 1) && (cluster - 4) / 2 < clusters)
                put(block, i * width, (cluster - 4) / 2 + 1 == clusters ? (f.fat32 ? 0x0fffffffu : 0xffffu) : cluster + 2, width);
        }
    } else if (number >= data + 2 && !((number - data) & 1)) {
        const size_t index = (number - data - 2) / 2;
        const size_t offset = index * 512;

        if (offset >= f.fail_at)
            return false;

        assert(offset < f.file.size());
        ++f.sectors.at(index);
        std::memcpy(block.data(), f.file.data() + offset, std::min(size_t(512), f.file.size() - offset));
    }

    std::memcpy(out, block.data(), 512);
    return true;
}

void fat_load(Fixture f, Error expected = Error::None) {
    for (bool fat32 : { false, true }) {
        Fixture             test = f;
        portaos::Fat        volume(sector, &test, fat32 ? 70000 : 5000);
        portaos::Fat::Entry entry;
        portaos::app::Image image;

        test.fat32 = fat32;
        test.sectors.resize((test.file.size() + 511) / 512);
        entry.cluster = 4;
        entry.size = test.file.size();
        assert(volume.mount());

        const Error result = portaos::app::load(volume, entry, 0x20008000, map, &test, image, test.identity.data());

        assert(result == expected);
        check(test, image, result);

        if (result == Error::None)
            assert(std::all_of(test.sectors.begin(), test.sectors.end(), [](unsigned n) { return n == 1; }));

        uint8_t byte;
        size_t  count;

        assert(!volume.read(&byte, 1, count));
    }
}

std::vector<uint8_t> file(const char *path) {
    std::ifstream input(path, std::ios::binary);

    assert(input);
    return { std::istreambuf_iterator<char>(input), {} };
}

}

int main(int argc, char **argv) {
    auto legacy = fixture();

    std::memcpy(legacy.file.data(), "PORTAPP", 8);
    run(legacy, Error::Format, true);
    fat_load(legacy, Error::Format);
    run(fixture(), Error::None);
    fat_load(fixture());

    struct Mutation {
        size_t   offset;
        uint32_t value;
        Error    error;
        bool     early;
    };

    const Mutation mutations[] = {
        { 4,         0,          Error::Format, true  },
        { 16,        3,          Error::Format, true  },
        { 18,        0,          Error::Format, true  },
        { 28,        0xfffffffc, Error::Format, true  },
        { 36,        0x05000400, Error::Format, true  },
        { 44,        65535,      Error::Format, true  },
        { 52,        0,          Error::Format, true  },
        { 84,        2,          Error::Format, true  },
        { 88,        0xfffffffc, Error::Format, true  },
        { 88,        52,         Error::Format, true  },
        { 100,       601,        Error::Format, true  },
        { 104,       0xffffffff, Error::Range,  true  },
        { 112,       3,          Error::Format, true  },
        { 116,       4,          Error::Format, true  },
        { 120,       Note,       Error::Format, true  },
        { 120,       256,        Error::Format, true  },
        { 24,        0x20008000, Error::Format, false },
        { 24,        0x2000b001, Error::Format, false },
        { Note,      7,          Error::Format, false },
        { Note + 4,  44,         Error::Format, false },
        { Note + 8,  2,          Error::Format, false },
        { Note + 12, 0,          Error::Format, false },
        { Note + 20, 2,          Error::Format, false },
        { Note + 24, 3,          Error::Layout, false },
        { Note + 28, 0,          Error::Layout, false },
        { Note + 48, 0x2000b000, Error::Range,  false },
        { Note + 48, 0x2000c004, Error::Range,  false },
        { Note + 52, 0xffffffff, Error::Range,  false },
        { Note + 56, 0x10000000, Error::Range,  false },
        { Note + 56, 0x10080001, Error::Range,  false },
        { Note + 60, 0x10080000, Error::Range,  false }
    };

    for (const auto &m : mutations) {
        auto f = fixture();

        put(f.file, m.offset, m.value);
        run(f, m.error, m.early);
    }

    for (uint32_t address : { 0x20000000u, 0x10017ff8u, 0xfffffff8u }) {
        auto f = fixture();

        put(f.file, 92, address);
        put(f.file, 96, address);
        run(f, Error::Range, true);
    }

    for (size_t stop : { size_t(10), size_t(100), size_t(500), size_t(1536), size_t(1799) }) {
        auto f = fixture();

        f.fail_at = stop;
        run(f, Error::Io, stop < 212);
    }

    auto f = fixture();

    f.fail_map = 2;
    run(f, Error::Range, true);
    f = fixture();
    f.fail_at = 1536;
    fat_load(f, Error::Io);
    f = fixture();
    f.identity[0] ^= 1;
    fat_load(f, Error::Layout);
    f = fixture();
    std::memcpy(f.file.data() + 212, f.file.data() + Note, 68);
    put(f.file, 56, 212);
    put(f.file, 88, 288);
    put(f.file, 120, 896);
    put(f.file, 152, 928);
    run(f, Error::None); // Note before the payload also works without seek.
    f = fixture();
    put(f.file, 124, 0x10000000);
    put(f.file, 128, 0x10000000);
    run(f, Error::Range, true); // Overlapping destination banks.
    f = fixture();
    put(f.file, 84, 0);
    put(f.file, 116, 0);
    put(f.file, Note + 56, 0);
    put(f.file, Note + 60, 0);
    put(f.file, Note + 64, 0);
    run(f, Error::None);

    if (argc == 3) {
        const auto identity = file(argv[2]);

        assert(identity.size() == 36);
        f = {};
        f.file = file(argv[1]);
        std::copy_n(identity.begin() + 16, 20, f.identity.begin());
        fat_load(f);
        std::printf("Actual app ELF: %zu bytes, each data sector read once on fragmented FAT16/FAT32\n", f.file.size());
    } else
        assert(argc == 1);

    std::puts("ELF metadata, memory bounds, BSS, failure paths and single-pass FAT load passed");
}
