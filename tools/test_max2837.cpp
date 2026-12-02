#include "boards/h4m/max2837.hpp"
#include "boards/h4m/rf_bus.hpp"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace {

uint16_t              registers[32];
std::vector<unsigned> writes;
unsigned              calls, fail_at;
bool                  enabled, receiving, mismatch;

bool io() {
    return ++calls != fail_at;
}

void reset() {
    calls = fail_at = 0;
    mismatch = false;
    writes.clear();
}

}

namespace portaos::rf_bus {

bool max_write(uint8_t address, uint16_t value) noexcept {
    assert(address < 32 && value < 1024);

    if (!io())
        return false;

    registers[address] = value;
    writes.push_back(address);
    return true;
}

bool max_read(uint8_t address, uint16_t &value) noexcept {
    if (!io())
        return false;

    // Real register 1 is excluded by HackRF's readback self-test.
    value = mismatch ? 0x3ff : registers[address] ^ (address == 1 ? 0x200 : 0);
    return true;
}

void max_shutdown() noexcept {
    enabled = receiving = false;
}

bool max_rx(bool receive) noexcept {
    enabled = true;
    receiving = receive;
    return true;
}

}

int main() {
    using namespace portaos::max2837;

    assert(!configure(2500000000u, 24, 32));
    assert(initialize() == 0);
    assert(enabled && !receiving);
    assert(registers[16] == 0x1d);                      // TX blocks/calibration disabled.
    assert(registers[9] == 0x18 && registers[29] == 3); // Fuse controls off.

    const unsigned init_calls = calls;

    for (unsigned failure = 1; failure <= init_calls; ++failure) {
        reset();
        fail_at = failure;
        assert(initialize() < 0);
        assert(!enabled && !receiving);
        assert(!configure(2500000000u, 24, 32));
    }

    reset();
    mismatch = true;
    assert(initialize() == -300 && !enabled);
    reset();
    assert(initialize() == 0);

    for (uint32_t frequency : { 2300000000u, 2399999999u, 2400000000u, 2499999999u, 2500000000u, 2599999999u, 2600000000u, 2700000000u }) {
        reset();
        assert(configure(frequency, 24, 32));
        assert(enabled && !receiving);

        const uint64_t q20 = (uint64_t(registers[19] & 255) << 20) |
                             (uint64_t(registers[18]) << 10) | registers[17];
        const uint64_t scaled = uint64_t(frequency) << 20;

        assert(q20 * 30000000 <= scaled && scaled - q20 * 30000000 < 30000000);
        assert((unsigned(registers[19]) >> 8) == (frequency < 2400000000u ? 0u : frequency < 2500000000u ? 1u
                                                                             : frequency < 2600000000u   ? 2u
                                                                                                         : 3u));
        assert(bool(registers[0] & 0x200) == (frequency >= 2500000000u));
        assert(writes[writes.size() - 3] == 18 && writes[writes.size() - 2] == 19 && writes.back() == 17);
        assert(registers[2] == 0x105 && registers[6] == 0x146);
    }

    const unsigned tune_calls = calls;

    for (unsigned failure = 1; failure <= tune_calls; ++failure) {
        reset();
        assert(initialize() == 0);
        reset();
        fail_at = failure;
        assert(!configure(2500000000u, 24, 32) && !enabled);
    }

    reset();
    assert(initialize() == 0);
    reset();
    assert(!configure(2299999999u, 24, 32));
    assert(!configure(2700000001u, 24, 32));
    assert(!configure(2500000000u, 41, 32));
    assert(!configure(2500000000u, 1, 32));
    assert(!configure(2500000000u, 24, 63));
    assert(!configure(2500000000u, 24, 1));
    assert(calls == 0);

    constexpr unsigned gain_code[] = { 7, 3, 6, 2, 4, 0 };

    for (unsigned lna = 0; lna <= 40; lna += 8)
        for (unsigned vga = 0; vga <= 62; vga += 2) {
            assert(configure(2500000000u, lna, vga));
            assert(((registers[1] >> 2) & 7) == gain_code[lna / 8]);
            assert((registers[5] & 31) == (31 ^ (vga / 2)));
        }

    invalidate();
    reset();
    assert(!configure(2500000000u, 24, 32) && calls == 0);
    std::puts("MAX2837 PLL/gain/order/failure checks passed");
}
