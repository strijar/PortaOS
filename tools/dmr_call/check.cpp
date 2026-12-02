#include "apps/dmr_voice/call_info.hpp"
#include "fixtures.hpp"
#include <cstdlib>
#include <cstring>
#include <call_info.hpp>

#ifdef M4
[[noreturn]] void fail(unsigned code) {
    uint32_t          args[] = { 0x20026, code };
    register unsigned r0 asm("r0") = 0x20;
    register void    *r1 asm("r1") = args;

    asm volatile("bkpt 0xab" : "+r"(r0) : "r"(r1) : "memory");
    for (;;) {
    }
}
#else
[[noreturn]] void fail(unsigned code) {
    std::exit(code);
}
#endif

namespace {

using portaos::dmr::CallInfo;
CallInfo    port;
DmrCallInfo reference;

void same() {
    if (port.source != reference.source || port.destination != reference.destination ||
        port.valid != reference.valid || port.private_call != reference.private_call)
        fail(1);
}

void reset() {
    port.reset();
    reference.reset();
    same();
}

void select(unsigned phase) {
    port.select(phase);
    reference.select(phase);
    same();
}

void boundary() {
    port.boundary();
    reference.boundary();
    same();
}

void header(const uint8_t *data, unsigned phase) {
    dmr_burst_t b {};

    std::memcpy(b.data, data, 33);
    b.timeslot = phase;
    b.has_sync = 1;
    b.sync_kind = DMR_SYNC_BS_DATA;
    port.header(b);
    reference.header(b);
    same();
}

void fragment(const uint8_t *data) {
    dmr_burst_t b {};
    dmr_emb_t   emb;

    std::memcpy(b.data, data, 33);

    if (dmr_emb_decode(&b, &emb)) {
        port.embedded(emb);
        reference.embedded(emb);
        same();
    }
}

}

int main() {
    for (unsigned phase = 1; phase <= 2; ++phase) {
        reset();
        select(phase);

        for (const auto &h : headers) {
            header(headers[0], phase);

            if (!port.valid || port.source != 2500693 || port.destination != 9)
                fail(2);

            header(h, phase);
        }

        for (const auto &sequence : embedded) {
            boundary();

            for (const auto &part : sequence)
                fragment(part);

            for (unsigned missing = 0; missing < 4; ++missing) {
                boundary();

                for (unsigned i = 0; i < 4; ++i)
                    if (i != missing)
                        fragment(sequence[i]);
            }
        }

        // Corrupt every byte after a valid LC, retaining reference semantics.

        for (unsigned byte = 0; byte < 33; ++byte) {
            uint8_t damaged[33];

            header(headers[0], phase);
            std::memcpy(damaged, headers[0], 33);
            damaged[byte] ^= 0xff;
            header(damaged, phase);
            boundary();

            for (unsigned i = 0; i < 4; ++i) {
                std::memcpy(damaged, embedded[0][i], 33);
                damaged[byte] ^= 0xff;
                fragment(damaged);
            }
        }

        select(3 - phase);
        reset();
    }
#ifdef M4
    fail(0);
#endif
}
