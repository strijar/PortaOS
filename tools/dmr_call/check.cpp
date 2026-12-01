#include "apps/dmr_voice/call_info.hpp"
#include "fixtures.hpp"
#include <cstdlib>
#include <cstring>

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
uint64_t time_index;

void require(bool condition, unsigned code) {
    if (!condition)
        fail(code);
}

dmr_burst_t burst(const uint8_t *data, bool sync = false, unsigned phase = 1) {
    dmr_burst_t b {};

    if (data)
        std::memcpy(b.data, data, 33);
    b.timeslot = phase;
    b.has_sync = sync;
    b.sync_kind = data ? DMR_SYNC_BS_DATA : DMR_SYNC_BS_VOICE;
    b.first_sample_index = time_index;
    time_index += 1152;
    return b;
}

void ids(const CallInfo &call, bool private_call = false) {
    require(call.valid && call.source == 2500693 && call.destination == 9 && call.private_call == private_call, 1);
}

void empty(const CallInfo &call) {
    require(!call.valid && !call.source && !call.destination && !call.private_call, 2);
}

void sequence(CallInfo &call, unsigned n = 0) {
    for (unsigned j = 0; j < 4; ++j)
        call.process(burst(embedded[n][j]));
}

}

int main() {
    CallInfo call;

    // Independent known center words from libdmr test.yaml/test_embedded.c.

    const uint64_t words[] = { 0x0200050c0373, 0x06000a050396, 0x060c03220f96, 0x0400272d2ee5 };

    for (unsigned corrected = 0; corrected < 2; ++corrected) {
        call.reset();
        call.process(burst(nullptr, true));

        for (unsigned part = 0; part < 4; ++part) {
            auto b = burst(nullptr);

            for (unsigned bit = 0; bit < 48; ++bit) {
                unsigned index = 108 + bit;

                b.data[index / 8] |= ((words[part] >> (47 - bit)) & 1) << (7 - index % 8);
            }

            if (corrected && part == 0)
                b.data[116 / 8] ^= 1 << (7 - 116 % 8);
            call.process(b);
        }

        ids(call);
        require(call.color_code == 0, 15);
    }

    for (unsigned pass = 0; pass < 2; ++pass) {
        call.reset();
        time_index = 0;
        call.process(burst(headers[0], true));
        ids(call);
        require(call.color_code == 3 && call.phase == 1, 3);
        auto corrected_header = burst(headers[1], true);

        corrected_header.data[12] ^= 0x28; // Two protected slot-type bits.
        call.process(corrected_header);
        ids(call, true);

        // The other phase cannot replace IDs, terminate, or refresh age.

        auto other = burst(headers[5], true, 2);

        call.process(other);
        ids(call, true);
        call.advance(CallInfo::Timeout - 1);
        ids(call, true);
        call.process(other);
        call.advance(1);
        empty(call);
        require(!call.phase && call.color_code == -1, 4);
        call.advance(~0u);
        empty(call);

        // Reject nonstandard/protected LC and clear old field values.

        for (unsigned n = 2; n < 5; ++n) {
            call.process(burst(headers[0], true));
            ids(call);
            call.process(burst(headers[n], true));
            empty(call);
        }

        call.process(burst(headers[0], true));
        call.process(burst(headers[5], true));
        empty(call);
        require(!call.phase, 5);

        // Corruption of the Full LC information must fail RS validation.

        call.process(burst(headers[0], true));
        auto damaged = burst(headers[0], true);

        std::memset(damaged.data, 0, 12);
        call.process(damaged);
        empty(call);

        call.reset();
        call.process(burst(nullptr, true));
        sequence(call);
        ids(call);
        require(call.color_code == 3, 6);
        call.process(burst(nullptr, true));

        for (unsigned part = 0; part < 4; ++part) {
            ++time_index; // Small PHY timing drift must not break LC assembly.
            call.process(burst(embedded[1][part]));
        }

        ids(call, true);

        // Privacy clears IDs; clear EMB must build a fresh valid LC.

        call.process(burst(embedded[2][0]));
        empty(call);
        require(call.privacy, 7);
        sequence(call, 2);
        empty(call);
        sequence(call);
        ids(call);
        require(!call.privacy, 8);

        // CC changes cannot splice fragments into the old LC.

        call.process(burst(embedded[0][0]));
        call.process(burst(embedded[3][1]));
        empty(call);
        call.process(burst(embedded[3][2]));
        call.process(burst(embedded[3][3]));
        empty(call);
        sequence(call, 3);
        ids(call);
        require(call.color_code == 4, 9);

        // A corrupt final embedded payload must not preserve old IDs.

        call.process(burst(embedded[0][0]));
        call.process(burst(embedded[0][1]));
        call.process(burst(embedded[0][2]));
        auto bad_lc = burst(embedded[0][3]);

        bad_lc.data[15] ^= 0xff;
        bad_lc.data[16] ^= 0xff;
        bad_lc.data[17] ^= 0xff;
        call.process(bad_lc);
        empty(call);
        sequence(call);
        ids(call);

        // Find an uncorrectable protected EMB word; preserve its fragment.

        auto bad_emb = burst(embedded[0][0]);
        bool rejected = false;

        for (unsigned mask = 1; mask < 256; ++mask) {
            dmr_emb_t decoded;
            auto      candidate = bad_emb;

            candidate.data[13] ^= mask >> 4;
            candidate.data[14] ^= (mask & 15) << 4;
            if (!dmr_emb_decode(&candidate, &decoded)) {
                bad_emb = candidate;
                rejected = true;
                break;
            }
        }
        require(rejected, 13);
        call.process(bad_emb);
        empty(call);
        require(call.color_code == -1, 14);
        sequence(call);
        ids(call);

        // Missing burst, duplicate and explicit retune.

        call.process(burst(embedded[0][0]));
        time_index += 1152;
        call.process(burst(embedded[0][2]));
        call.process(burst(embedded[0][3]));
        empty(call);
        sequence(call);
        ids(call);
        auto duplicate = burst(embedded[2][0]);

        duplicate.first_sample_index -= 1152;
        call.process(duplicate);
        ids(call);
        call.reset();
        empty(call);
        call.process(burst(embedded[0][0]));
        empty(call);
        require(!call.phase, 11);
        call.process(burst(headers[1], true, 2));
        ids(call, true);
        require(call.phase == 2, 12);
    }
#ifdef M4
    fail(0);
#endif
}
