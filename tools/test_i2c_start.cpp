#include "platform/lpc4320/i2c_start.hpp"
#include <cassert>
#include <cstdint>
#include <initializer_list>

namespace {

struct Peripheral {
    bool     si, busy, sta = false, immediate;
    unsigned status, unintended_transfers = 0;

    void advance() {
        if (si)
            return;

        if (sta) {
            status = busy ? 0x10 : 0x08;
            busy = true;
            si = true;
        } else if (busy) {
            ++unintended_transfers;
            status = 0x28;
            si = true;
        }
    }

    struct Register {
        Peripheral &bus;
        bool        clear;

        void operator=(unsigned value) {
            if (clear) {
                assert(value == 8);
                bus.si = false;
            } else {
                assert(value == 32);
                bus.sta = true;
            }

            if (bus.immediate)
                bus.advance();
        }
    };
};

}

int main() {
    for (bool immediate : { false, true }) {
        for (bool repeated : { false, true }) {
            Peripheral           bus { repeated, repeated, false, immediate, repeated ? 0x28u : 0xf8u };
            Peripheral::Register set { bus, false }, clear { bus, true };

            portaos::i2c_start_condition(set, clear, repeated);
            bus.advance();
            assert(bus.si);
            assert(bus.status == (repeated ? 0x10u : 0x08u));
            assert(bus.unintended_transfers == 0);
        }
    }
}
