#include "boards/h4m/sample_clock.hpp"
#include "boards/h4m/clock_bus.hpp"
#include <cassert>
#include <cstdint>
#include <cstring>
#include <initializer_list>

namespace {

uint8_t  registers[256], original[256];
unsigned operations, writes, fail_at;
bool     persistent, corrupt;

bool failure() {
    ++operations;
    return fail_at && (operations == fail_at || (persistent && operations > fail_at));
}

void fixture() {
    fail_at = 0;
    persistent = corrupt = false;
    assert(portaos::sample_clock::stop());
    std::memset(registers, 0xa5, sizeof(registers));
    registers[0] = 0;
    registers[3] = 0x7f;
    registers[15] = 0;
    registers[23] = 0x4c;
    registers[91] = 20;
    registers[92] = 0;
    registers[187] = 0; // Bootstrap disables all fanout paths.
    const uint8_t pll[] = { 0, 1, 0, 14, 0, 0, 0, 0 };

    std::memcpy(registers + 26, pll, sizeof(pll));
    std::memcpy(original, registers, sizeof(registers));
    operations = writes = 0;
}

void isolated() {
    for (unsigned i = 0; i < 256; ++i)
        if (i != 3 && i != 187 && !(i >= 16 && i <= 18) && i != 20 && i != 21 && !(i >= 42 && i <= 65) && !(i >= 74 && i <= 89))
            assert(registers[i] == original[i]);

    assert((registers[3] & 0xc8) == (original[3] & 0xc8));
    assert((registers[187] & ~0x10) == (original[187] & ~0x10));
}

}

namespace portaos::clock_bus {

bool read(uint8_t address, uint8_t &value) noexcept {
    if (failure())
        return false;

    value = registers[address];

    if (corrupt && address == 45)
        value ^= 1;

    return true;
}

bool write(uint8_t address, uint8_t value) noexcept {
    ++writes;
    assert(address == 3 || address == 187 || (address >= 16 && address <= 18) || address == 20 || address == 21 || (address >= 42 && address <= 65) || (address >= 74 && address <= 89));
    if (address != 3)
        assert((registers[3] & 0x37) == 0x37);
    if (failure())
        return false;

    // CLK1/2 select MS0 rather than their own divider. Clearing their output
    // disable bits without MS fanout leaves the CPLD/SGPIO clocks disconnected.
    if (address == 3 && !(value & 6))
        assert(registers[187] & 0x10);

    registers[address] = value;
    return true;
}

}

int main() {
    fixture();
    assert(portaos::sample_clock::prepare() == 0);
    const unsigned successful_operations = operations;
    const uint32_t p1 = ((registers[44] & 3) << 16) | (registers[45] << 8) | registers[46];
    const uint32_t p2 = ((registers[47] & 15) << 16) | (registers[48] << 8) | registers[49];
    const uint32_t p3 = ((registers[47] >> 4) << 16) | (registers[42] << 8) | registers[43];

    // Invert the datasheet encoding, check exact rational frequency (no float).
    assert(uint64_t(800000000) * 128 * p3 == uint64_t(4915200) * (uint64_t(p1 + 512) * p3 + p2));
    assert(((registers[44] >> 4) & 7) == 1); // CLK0 /2 = 2.4576 MHz.
    assert(((registers[52] >> 4) & 7) == 0 && ((registers[60] >> 4) & 7) == 0);
    assert(registers[20] == 0x5e && registers[21] == 0x4d);
    for (unsigned base : { 74u, 82u }) {
        const uint32_t int_p1 = (registers[base + 3] << 8) | registers[base + 4];
        assert(int_p1 + 512 == 128 * 20 && registers[base + 1] == 1);
    }
    assert(registers[16] == 0x0f && registers[17] == 0x58 && registers[18] == 0x48);
    assert((registers[3] & 0x37) == 0 && registers[187] == 0x10);
    assert(portaos::sample_clock::prepare() == -1);
    isolated();
    assert(portaos::sample_clock::stop());
    assert((registers[3] & 0x37) == 0x37 && (registers[16] & 128) && (registers[17] & 128) && (registers[18] & 128));
    isolated();

    fixture();
    registers[187] = original[187] = 0xc0; // Preserve unrelated XO/CLKIN fanout.
    assert(portaos::sample_clock::prepare() == 0 && registers[187] == 0xd0);
    isolated();
    assert(portaos::sample_clock::stop());
    isolated();

    for (unsigned fail = 1; fail <= successful_operations; ++fail) {
        fixture();
        fail_at = fail;
        assert(portaos::sample_clock::prepare() < 0);
        fail_at = 0;
        assert(portaos::sample_clock::stop());
        assert((registers[3] & 0x37) == 0x37);
        isolated();
    }

    fixture();
    registers[26] ^= 1;
    assert(portaos::sample_clock::prepare() == -2 && writes == 0);
    fixture();
    registers[0] = 0x20;
    assert(portaos::sample_clock::prepare() == -2 && writes == 0);
    fixture();
    corrupt = true;
    assert(portaos::sample_clock::prepare() == -3);
    isolated();

    fixture();
    assert(portaos::sample_clock::prepare() == 0);
    fail_at = operations + 1;
    persistent = true;
    assert(!portaos::sample_clock::stop());
    assert(portaos::sample_clock::prepare() == -1);
    fail_at = 0;
    assert(portaos::sample_clock::stop());
    isolated();
}
