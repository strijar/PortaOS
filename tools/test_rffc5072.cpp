#include "boards/h4m/rffc5072.hpp"
#include "boards/h4m/rf_bus.hpp"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace {

uint16_t              registers[32];
std::vector<unsigned> writes;
unsigned              calls, fail_at;
bool                  held, mismatch;

void reset() {
    calls = fail_at = 0;
    writes.clear();
    mismatch = false;
}

}

namespace portaos::rf_bus {

bool mixer_reset() noexcept {
    held = false;
    return true;
}

void mixer_hold_reset() noexcept {
    held = true;
}

bool mixer_transfer(bool read, uint8_t address, uint16_t &value) noexcept {
    assert(address < 32 && !held);

    if (++calls == fail_at)
        return false;

    if (read)
        value = mismatch ? 0xffff : registers[address];
    else {
        registers[address] = value;
        writes.push_back(address);
    }

    return true;
}

}

int main() {
    using namespace portaos::rffc5072;

    assert(!configure(3000000000ull));
    assert(initialize());
    assert(writes.front() == 22 && registers[22] == 0x0207);
    assert(registers[21] == 0xa000); // Disabled, bank 2, three-wire.

    const unsigned init_calls = calls;

    for (unsigned failure = 1; failure <= init_calls; ++failure) {
        reset();
        fail_at = failure;
        assert(!initialize() && held);
        assert(!configure(3000000000ull));
    }

    reset();
    mismatch = true;
    assert(!initialize() && held);
    reset();
    assert(initialize());

    for (uint64_t frequency : { 84375000ull, 675000000ull, 1350000000ull, 2699999999ull, 2700000000ull, 3200000000ull, 3200000001ull, 5400000000ull }) {
        reset();
        assert(configure(frequency));

        const unsigned prescaler = (registers[15] >> 2) & 3;
        const unsigned divider = (registers[15] >> 4) & 7;
        const uint64_t vco = frequency << divider;
        const uint64_t n = (uint64_t(registers[15] >> 7) << 24) |
                           (uint64_t(registers[16]) << 8) | (registers[17] >> 8);
        const uint64_t scaled = vco << (24 - prescaler);

        assert(vco >= 2700000000ull && vco <= 5400000000ull && divider <= 5);
        assert(!divider || (vco >> 1) < 2700000000ull);
        assert(prescaler == (vco > 3200000000ull ? 2u : 1u));
        assert(n * 40000000 <= scaled && scaled - n * 40000000 < 40000000);
        assert(writes.front() == 21 && writes.back() == 21);
        assert(registers[21] == 0xe000 && registers[22] == 0x0207);
        assert((registers[0] & 7) == (prescaler == 2 ? 3 : 2));
    }

    const unsigned tune_calls = calls;

    for (unsigned failure = 1; failure <= tune_calls; ++failure) {
        reset();
        assert(initialize());
        reset();
        fail_at = failure;
        assert(!configure(3000000000ull) && held);
    }

    reset();
    assert(initialize());
    reset();
    assert(!configure(84374999ull) && !configure(5400000001ull) && calls == 0);
    invalidate();
    assert(!configure(3000000000ull) && calls == 0);
    std::puts("RFFC5072 divider/PLL/order/failure checks passed");
}
