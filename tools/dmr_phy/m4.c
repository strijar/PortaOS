/* Cortex-M4 execution of the same imported PHY and real 19.2 kHz IQ fixtures.
 * Standalone oracle: no claim about the final app's combined RAM/stack layout. */

#include <dmr/phy.h>
#include <stdint.h>
#include <string.h>
#include "fixtures.h"
#include "phy/matched_filter.h"
#include "phy/discriminator.h"

int discriminator_check(float *maximum);

/* Exact current Pipeline::phy_storage_ budget on M4, not host sizeof. */

_Alignas(8) static uint8_t storage[3608];
static unsigned    count;
static dmr_burst_t received;

/* With QEMU -icount shift=0 this measures virtual time driven by executed
 * instructions. SysTick is NOT a cycle-accurate model of the LPC4320. */

static volatile uint32_t *const systick = (volatile uint32_t *) 0xe000e010;

static void timer_start(void) {
    systick[0] = 0;
    systick[1] = 0xffffff;
    systick[2] = 0;
    systick[0] = 5; /* Processor clock, no IRQ. */
}

static unsigned timer_stop(void) {
    unsigned remaining = systick[2];
    unsigned control = systick[0];

    systick[0] = 0;

    /* Reject overflow instead of silently reporting a wrapped duration. */

    return control & (1u << 16) ? 0 : 0xffffff - remaining;
}

static void report(const char *label, unsigned value) {
    char     text[32];
    unsigned length = 0;

    while (*label)
        text[length++] = *label++;

    char     digits[10];
    unsigned count = 0;

    do {
        digits[count++] = '0' + value % 10;
        value /= 10;
    } while (value);

    while (count)
        text[length++] = digits[--count];

    text[length++] = '\n';
    text[length] = 0;

    register unsigned    r0 __asm__("r0") = 4;
    register const char *r1 __asm__("r1") = text;

    __asm__ volatile("bkpt 0xab" : "+r"(r0) : "r"(r1) : "memory");
}

/* Independent double-precision causal convolution: catches coefficient order,
 * history/reset errors and in-place processing across irregular chunk sizes. */

#include "phy/rrc_taps.inc"

static float          fir_input[1024], fir_output[1024];
static volatile float fir_sink;

static int filter_check(void) {
    dmr_matched_filter_t filter;
    uint32_t             random = 1;

    for (unsigned i = 0; i < 1024; ++i) {
        random = random * 1664525u + 1013904223u;
        fir_input[i] = i < 64 ? (i == 0 ? 4000.0f : 0.0f) : i < 128 ? 4000.0f
                                                                    : (float) ((int32_t) (random >> 16) - 32768) / 8;
    }

    if (dmr_matched_filter_init_with_delay(&filter, 2) ||
        dmr_matched_filter_init_with_delay(&filter, 6))
        return 1;

    for (unsigned delay = 3; delay <= 5; ++delay) {
        if (!dmr_matched_filter_init_with_delay(&filter, delay))
            return 2;

        const float *taps = delay == 3 ? rrc_3 : delay == 4 ? rrc_4
                                                            : rrc_5;

        for (unsigned pass = 0; pass < 3; ++pass) {
            dmr_matched_filter_reset(&filter);
            memcpy(fir_output, fir_input, sizeof(fir_input));

            for (unsigned offset = 0; offset < 1024;) {
                unsigned chunk = pass == 0 ? 1 : pass == 1 ? 17
                                                           : 129;

                if (chunk > 1024 - offset)
                    chunk = 1024 - offset;

                dmr_matched_filter_process(&filter, (pass == 2 ? fir_output : fir_input) + offset, chunk, fir_output + offset);
                offset += chunk;
            }

            for (unsigned i = 0; i < 1024; ++i) {
                double expected = 0;

                for (unsigned tap = 0; tap < 8 * delay + 1 && tap <= i; ++tap)
                    expected += (double) taps[tap] * fir_input[i - tap];

                double error = fir_output[i] - expected;

                /* 0.01 Hz at a several-kHz discriminator input. */

                if (!(error >= -0.01 && error <= 0.01))
                    return 3;
            }
        }

        dmr_matched_filter_reset(&filter);
        timer_start();

        for (unsigned pass = 0; pass < 8; ++pass)
            for (unsigned i = 0; i < 1024; ++i)
                dmr_matched_filter_process(&filter, fir_input + i, 1, fir_output + i);

        unsigned elapsed = timer_stop();

        fir_sink = fir_output[1023];

        if (!elapsed)
            return 4;

        report(delay == 3 ? "FIR25=" : delay == 4 ? "FIR33="
                                                  : "FIR41=",
               elapsed);
    }

    return 0;
}

static void finish(unsigned code) {
    uint32_t          args[] = { 0x20026, code };
    register uint32_t r0 __asm__("r0") = 0x20;
    register void    *r1 __asm__("r1") = args;

    __asm__ volatile("bkpt 0xab" : "+r"(r0) : "r"(r1) : "memory");

    for (;;) {
    }
}

static void burst(void *cookie, const dmr_burst_t *value) {
    (void) cookie;
    received = *value;
    ++count;
}

static void feed(dmr_phy_rx_t *rx, const float (*samples)[2], unsigned length) {
    for (unsigned i = 0; i < length; ++i) {
        float complex sample = samples[i][0] + I * samples[i][1];

        dmr_phy_rx_process(rx, &sample, 1);
    }
}

int main(void) {
    float maximum;

    if (discriminator_check(&maximum))
        finish(9);

    report("DISC_ERROR_uHz=", (unsigned) (maximum * 1000000.0f + 0.5f));

    dmr_discriminator_t discriminator;

    dmr_discriminator_reset(&discriminator);
    timer_start();

    for (unsigned pass = 0; pass < 8; ++pass) {
        for (unsigned i = 0; i < sizeof(iq0) / sizeof(*iq0); ++i) {
            const float complex sample = CMPLXF(iq0[i][0], iq0[i][1]);

            dmr_discriminator_process(&discriminator, &sample, 1, fir_output);
        }
    }

    unsigned discriminator_elapsed = timer_stop();

    if (!discriminator_elapsed)
        finish(10);

    report("DISC=", discriminator_elapsed);

    if (filter_check())
        finish(7);

    const dmr_phy_rx_config_t config = { .burst_callback = burst, .track_timeslots = 1 };
    dmr_phy_rx_t             *rx = dmr_phy_rx_init(storage, sizeof(storage), &config);

    if (!rx)
        finish(1);

    timer_start();

    for (unsigned pass = 0; pass < 4; ++pass) {
        const unsigned fixture = pass % 2;

        dmr_phy_rx_reset(rx);
        count = 0;
        feed(rx, fixture ? iq1 : iq0, fixture ? sizeof(iq1) / sizeof(*iq1) : sizeof(iq0) / sizeof(*iq0));

        if (count != 1 || received.sync_kind != DMR_SYNC_MS_VOICE ||
            !received.has_sync || received.timeslot != 1 ||
            received.first_sample_index != (fixture ? 735 : 623))
            finish(2);

        for (unsigned i = 0; i < 132; ++i) {
            unsigned dibit = (received.data[i / 4] >> (6 - 2 * (i % 4))) & 3;

            if (dibit != (unsigned) (expected[fixture][i] - '0'))
                finish(3);
        }
    }

    /* Stop/retune mid-burst must drop pending payload, then reacquire. */

    dmr_phy_rx_reset(rx);
    count = 0;
    feed(rx, iq0, 973);

    if (count)
        finish(4);

    dmr_phy_rx_reset(rx);
    feed(rx, iq0 + 973, sizeof(iq0) / sizeof(*iq0) - 973);

    if (count)
        finish(5);

    dmr_phy_rx_reset(rx);
    feed(rx, iq0, sizeof(iq0) / sizeof(*iq0));

    if (count != 1)
        finish(6);

    unsigned elapsed = timer_stop();

    if (!elapsed)
        finish(8);

    report("PHY=", elapsed);
    finish(0);
}
