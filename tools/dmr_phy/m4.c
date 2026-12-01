/* Cortex-M4 execution of the same imported PHY and real 19.2 kHz IQ fixtures.
 * Standalone oracle: no claim about the final app's combined RAM/stack layout. */
#include <dmr/phy.h>
#include <stdint.h>
#include <string.h>
#include "fixtures.h"

_Alignas(8) static uint8_t storage[4096];
static unsigned count;
static dmr_burst_t received;

static void finish(unsigned code) {
    uint32_t args[] = {0x20026, code};
    register uint32_t r0 __asm__("r0") = 0x20;
    register void* r1 __asm__("r1") = args;
    __asm__ volatile("bkpt 0xab" : "+r"(r0) : "r"(r1) : "memory");
    for (;;) {}
}

static void burst(void* cookie, const dmr_burst_t* value) {
    (void)cookie;
    received = *value;
    ++count;
}

static void feed(dmr_phy_rx_t* rx, const float (*samples)[2], unsigned length) {
    for (unsigned i = 0; i < length; ++i) {
        float complex sample = samples[i][0] + I * samples[i][1];
        dmr_phy_rx_process(rx, &sample, 1);
    }
}

int main(void) {
    const dmr_phy_rx_config_t config = {.burst_callback = burst, .track_timeslots = 1};
    dmr_phy_rx_t* rx = dmr_phy_rx_init(storage, sizeof(storage), &config);
    if (!rx) finish(1);
    for (unsigned pass = 0; pass < 4; ++pass) {
        const unsigned fixture = pass % 2;
        dmr_phy_rx_reset(rx);
        count = 0;
        feed(rx, fixture ? iq1 : iq0, fixture ? sizeof(iq1) / sizeof(*iq1) : sizeof(iq0) / sizeof(*iq0));
        if (count != 1 || received.sync_kind != DMR_SYNC_MS_VOICE ||
            !received.has_sync || received.timeslot != 1 ||
            received.first_sample_index != (fixture ? 735 : 623)) finish(2);
        for (unsigned i = 0; i < 132; ++i) {
            unsigned dibit = (received.data[i / 4] >> (6 - 2 * (i % 4))) & 3;
            if (dibit != (unsigned)(expected[fixture][i] - '0')) finish(3);
        }
    }
    /* Stop/retune mid-burst must drop pending payload, then reacquire. */
    dmr_phy_rx_reset(rx);
    count = 0;
    feed(rx, iq0, 973);
    if (count) finish(4);
    dmr_phy_rx_reset(rx);
    feed(rx, iq0 + 973, sizeof(iq0) / sizeof(*iq0) - 973);
    if (count) finish(5);
    dmr_phy_rx_reset(rx);
    feed(rx, iq0, sizeof(iq0) / sizeof(*iq0));
    if (count != 1) finish(6);
    finish(0);
}
