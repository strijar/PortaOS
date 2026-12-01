#include "storage/fat.hpp"
#include <array>
#include <map>
#include <cassert>
#include <cstring>
#include <cstdint>
#include <string>

namespace {

using Sector = std::array<uint8_t, 512>;
struct Disk {
    std::map<uint32_t, Sector> data;
    uint32_t                   size = 0;
    unsigned                   reads = 0;
    bool                       io_error = false;
};
void w16(uint8_t *p, uint16_t n) {
    p[0] = n;
    p[1] = n >> 8;
}

void w32(uint8_t *p, uint32_t n) {
    w16(p, n);
    w16(p + 2, n >> 16);
}

bool read(void *context, uint32_t block, uint8_t *out) {
    auto &disk = *static_cast<Disk *>(context);

    assert(block < disk.size);
    ++disk.reads;
    if (disk.io_error)
        return false;

    const auto found = disk.data.find(block);

    if (found == disk.data.end())
        std::memset(out, 0, 512);
    else
        std::memcpy(out, found->second.data(), 512);
    return true;
}

void entry(uint8_t *p, const char *name, uint8_t flags = 0) {
    std::memcpy(p, name, 11);
    p[11] = flags;
    w32(p + 28, 1234);
}

Disk image(bool fat32, uint32_t base = 0) {
    Disk           disk;
    const uint32_t count = fat32 ? 70000 : 5000;
    auto          &boot = disk.data[base];

    disk.size = count + base;
    boot[0] = 0xeb;
    boot[510] = 0x55;
    boot[511] = 0xaa;
    w16(boot.data() + 11, 512);
    boot[13] = 1;
    boot[16] = 1;
    w16(boot.data() + 14, 1);
    w32(boot.data() + 32, count);
    if (fat32) {
        w32(boot.data() + 36, 600);
        w32(boot.data() + 44, 2);
    } else {
        w16(boot.data() + 17, 32);
        w16(boot.data() + 22, 20);
    }

    if (base) {
        auto &mbr = disk.data[0];

        mbr[510] = 0x55;
        mbr[511] = 0xaa;
        mbr[450] = fat32 ? 0x0c : 6;
        w32(mbr.data() + 454, base);
        w32(mbr.data() + 458, count);
    }
    auto &root = disk.data[base + (fat32 ? 601 : 21)];

    entry(root.data(), "LONGNAME   ", 15);
    entry(root.data() + 32, "VOLUME     ", 8);
    entry(root.data() + 64, "DELETED TXT");
    root[64] = 0xe5;
    entry(root.data() + 96, "HELLO   TXT");
    entry(root.data() + 128, "APPS       ", 16);
    return disk;
}

}

int main() {
    using Fat = portaos::Fat;
    Fat::Entry entries[8];
    size_t     count;
    bool       more;

    for (bool fat32 : { false, true }) {
        for (uint32_t base : { 0u, 2048u }) {
            auto disk = image(fat32, base);
            Fat  fat(read, &disk, disk.size);

            assert(fat.mount() && fat.fat32() == fat32);
            assert(fat.list(0, entries, 1, count, more) && count == 1 && more);
            assert(std::strcmp(entries[0].name, "HELLO.TXT") == 0 && entries[0].size == 1234);
            assert(fat.list(1, entries, 8, count, more) && count == 1 && !more);
            assert(std::strcmp(entries[0].name, "APPS") == 0 && entries[0].directory);
        }
    }
    // LFN chains cross sectors and non-contiguous FAT32 clusters.
    for (bool fat32 : { false, true }) {
        for (unsigned length : { 1u, 13u, 26u, 255u, 256u }) {
            for (unsigned damage = 0; damage < 11; ++damage) {
                auto              disk = image(fat32);
                const uint32_t    first = fat32 ? 601 : 21, second = fat32 ? 607 : 22;
                auto              record = [&](unsigned slot) { return disk.data[slot < 16 ? first : second].data() + (slot % 16) * 32; };
                const std::string name = length == 26 ? "Long mixed case name 1.txt" : std::string(length, 'a');
                const unsigned    parts = (length + 12) / 13;
                const char        alias[] = "LONGNA~1TXT";
                uint8_t           sum = 0;

                disk.data[first].fill(0);
                disk.data[second].fill(0);
                for (unsigned i = 0; i < 10; ++i)
                    record(i)[0] = 0xe5;
                if (fat32) {
                    w32(disk.data[1].data() + 8, 8);
                    w32(disk.data[1].data() + 32, 0x0fffffff);
                }
                for (unsigned i = 0; i < 11; ++i)
                    sum = uint8_t((sum >> 1) | (sum << 7)) + alias[i];
                for (unsigned i = 0; i < parts; ++i) {
                    auto              *p = record(10 + i);
                    const unsigned     ordinal = parts - i;
                    constexpr unsigned offsets[] = { 1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30 };

                    p[0] = ordinal | (i == 0 ? 0x40 : 0);
                    p[11] = 15;
                    p[13] = sum;
                    for (unsigned j = 0; j < 13; ++j) {
                        const unsigned index = (ordinal - 1) * 13 + j;

                        w16(p + offsets[j], index < length ? uint8_t(name[index]) : index == length ? 0
                                                                                                    : 0xffff);
                    }
                }
                entry(record(10 + parts), alias, 16);
                w16(record(10 + parts) + 26, 4);
                entry(record(11 + parts), "NEXT    TXT");
                auto *last = record(9 + parts);

                switch (damage) {
                    case 1:
                        record(10)[13] ^= 1;
                        break;
                    case 2:
                        last[0] = 2;
                        break;
                    case 3:
                        last[12] = 1;
                        break;
                    case 4:
                        last[26] = 1;
                        break;
                    case 5:
                        w16(last + 1, 0x410);
                        break;
                    case 6:
                        record(10)[0] &= ~0x40;
                        break;
                    case 7:
                        last[0] = 0xe5;
                        break;
                    case 8:
                        w16(last + 1, '/');
                        break;
                    case 9:
                        w16(last + 1, 0);
                        w16(last + 3, 'X');
                        break;
                    case 10:
                        record(10)[0] = 0x55;
                        break;
                }
                Fat fat(read, &disk, disk.size);

                assert(fat.mount());
                assert(fat.list(0, entries, 1, count, more) && count == 1 && more);
                assert(std::strcmp(entries[0].name, (damage || length > 255) ? "LONGNA~1.TXT" : name.c_str()) == 0);
                assert(entries[0].directory && entries[0].cluster == 4);
                assert(fat.list(1, entries, 1, count, more) && count == 1 && !more);
                assert(std::strcmp(entries[0].name, "NEXT.TXT") == 0);
            }
        }
    }
    // Subdirectories use cluster chains on both FAT16 and FAT32.
    for (bool fat32 : { false, true }) {
        auto           disk = image(fat32);
        const uint32_t data = fat32 ? 601 : 23;
        auto          &root = disk.data[fat32 ? 601 : 21];
        w16(root.data() + 128 + 26, 4);
        disk.data[data + 2].fill(0xe5);
        entry(disk.data[data + 2].data(), ".          ", 16);
        entry(disk.data[data + 2].data() + 32, "..         ", 16);
        entry(disk.data[data + 3].data(), "NESTED  TXT");
        if (fat32)
            w32(disk.data[1].data() + 16, 5);
        else
            w16(disk.data[1].data() + 8, 5);
        Fat fat(read, &disk, disk.size);

        assert(fat.mount());
        assert(fat.list(1, entries, 8, count, more) && entries[0].cluster == 4);
        assert(fat.list(0, entries, 8, count, more, 4) && count == 1 && !more);
        assert(std::strcmp(entries[0].name, "NESTED.TXT") == 0);
        assert(!fat.list(0, entries, 8, count, more, 1));
        assert(!fat.list(0, entries, 8, count, more, 0xfffffff));
    }
    // FAT32 cluster chain, active FAT selection, and a cycle with no terminator.
    auto disk = image(true);
    disk.data[0][16] = 2;
    disk.data[0][40] = 0x81;
    disk.data[1201].fill(0xe5);
    entry(disk.data[1202].data(), "SECOND  BIN");
    w32(disk.data[601].data() + 8, 3);
    Fat chained(read, &disk, disk.size);

    assert(chained.mount());
    assert(chained.list(0, entries, 8, count, more) && count == 1);
    assert(std::strcmp(entries[0].name, "SECOND.BIN") == 0);
    w32(disk.data[601].data() + 8, 0x0ffffff7);
    assert(!chained.list(0, entries, 8, count, more) && chained.error() == Fat::Error::Chain);
    w32(disk.data[601].data() + 8, 2);
    assert(!chained.list(0, entries, 8, count, more) && chained.error() == Fat::Error::Limit);
    assert(disk.reads < 600);

    // Invalid BPB/partition ranges cannot reach an out-of-device read.
    for (unsigned scenario = 0; scenario < 6; ++scenario) {
        auto bad = image(false, 2048);

        switch (scenario) {
            case 0:
                w32(bad.data[0].data() + 458, 0xffffffff);
                break;

            case 1:
                bad.data[2048][13] = 3;
                break;

            case 2:
                w16(bad.data[2048].data() + 22, 1);
                break;

            case 3:
                bad.data[2048][510] = 0;
                break;

            case 4:
                bad.data[2048][16] = 0;
                break;

            case 5:
                bad.io_error = true;
                break;
        }
        Fat fat(read, &bad, bad.size);

        assert(!fat.mount());
        assert(!fat.list(0, entries, 8, count, more));
    }
    auto failed = image(false);
    Fat  fat(read, &failed, failed.size);

    assert(fat.mount());
    failed.io_error = true;
    assert(!fat.list(0, entries, 8, count, more) && fat.error() == Fat::Error::Io);
}
