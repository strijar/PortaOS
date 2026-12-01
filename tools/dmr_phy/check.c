/* C11 harness for the imported C99 complex PHY interface. No RF hardware. */
#include <dmr/phy.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef REFERENCE
void* dmr_rx_allocate(size_t size) { return calloc(1, size); }
void dmr_rx_release(void* memory) { free(memory); }
#endif

typedef struct {
    unsigned count;
    dmr_burst_t burst;
} result_t;

static void burst(void* cookie, const dmr_burst_t* value) {
    result_t* result = cookie;
    result->burst = *value;
    ++result->count;
}

static void compare(const result_t* a, const result_t* b) {
    assert(a->count == 1 && b->count == 1);
    assert(memcmp(a->burst.data, b->burst.data, 33) == 0);
    assert(a->burst.first_sample_index == b->burst.first_sample_index);
    assert(a->burst.has_sync == b->burst.has_sync);
    assert(a->burst.sync_kind == b->burst.sync_kind);
    assert(a->burst.timeslot == b->burst.timeslot);
    assert(a->burst.cfo_hz == b->burst.cfo_hz);
    assert(a->burst.sync_score == b->burst.sync_score);
}

int main(int argc, char** argv) {
    assert(argc == 2);
    FILE* input = fopen(argv[1], "rb");
    assert(input);
    float complex iq[4096];
    size_t count = fread(iq, sizeof(*iq), 4096, input);
    assert(count > 1000 && count < 4096 && !ferror(input));
    assert(fgetc(input) == EOF);
    fclose(input);
    result_t result = {0};
    dmr_phy_rx_config_t config = {.burst_callback = burst,
        .callback_context = &result, .track_timeslots = 1};
#ifdef REFERENCE
    dmr_phy_rx_t* rx = dmr_phy_rx_create(&config);
#else
    size_t size = dmr_phy_rx_storage_size();
    unsigned char* memory = malloc(size + 16);
    assert(memory);
    memset(memory, 0xa5, size + 16);
    assert(!dmr_phy_rx_init(NULL, size, &config));
    assert(!dmr_phy_rx_init(memory, size - 1, &config));
    assert(!dmr_phy_rx_init(memory + 1, size, &config));
    assert(!dmr_phy_rx_init(memory, size, NULL));
    config.matched_filter_delay_symbols = 2;
    assert(!dmr_phy_rx_init(memory, size, &config));
    config.matched_filter_delay_symbols = 0;
    dmr_phy_rx_t* rx = dmr_phy_rx_init(memory, size, &config);
#endif
    assert(rx);
    dmr_phy_rx_process(rx, iq, count);
    assert(result.count == 1 && result.burst.has_sync);
    assert(result.burst.sync_kind == DMR_SYNC_MS_VOICE);
    const result_t golden = result;
    for (size_t chunk = 1; chunk <= 257; chunk += 128) {
        dmr_phy_rx_reset(rx);
        memset(&result, 0, sizeof(result));
        for (size_t offset = 0; offset < count; offset += chunk) {
            size_t n = count - offset < chunk ? count - offset : chunk;
            dmr_phy_rx_process(rx, iq + offset, n);
        }
        compare(&golden, &result);
    }
    /* A reset or lost/non-finite IQ inside a pending burst must prevent its
     * tail from being delivered; subsequent input must reacquire cleanly. */
    size_t split = (size_t)golden.burst.first_sample_index + 350;
    assert(split < count);
    for (unsigned mode = 0; mode < 3; ++mode) {
        dmr_phy_rx_reset(rx);
        memset(&result, 0, sizeof(result));
        dmr_phy_rx_process(rx, iq, split);
        assert(result.count == 0);
        if (mode == 0) {
            dmr_phy_rx_reset(rx);
        } else {
            float complex gap = mode == 1 ? CMPLXF(NAN, 0) : CMPLXF(0, INFINITY);
            dmr_phy_rx_process(rx, &gap, 1);
        }
        dmr_phy_rx_process(rx, iq + split, count - split);
        assert(result.count == 0);
        dmr_phy_rx_reset(rx);
        dmr_phy_rx_process(rx, iq, count);
        compare(&golden, &result);
    }
    dmr_phy_rx_reset(rx);
    memset(&result, 0, sizeof(result));
    memset(iq, 0, sizeof(iq));
    dmr_phy_rx_process(rx, iq, 4096);
    assert(result.count == 0);
    printf("%llu %u %u ", (unsigned long long)golden.burst.first_sample_index,
           golden.burst.timeslot, golden.burst.sync_kind);
    for (unsigned i = 0; i < 132; ++i)
        printf("%u", (golden.burst.data[i / 4] >> (6 - 2 * (i % 4))) & 3);
    printf("\n");
#ifdef REFERENCE
    dmr_phy_rx_destroy(rx);
#else
    for (size_t i = size; i < size + 16; ++i) assert(memory[i] == 0xa5);
    fprintf(stderr, "PHY state: %zu bytes; chunks/reset/IQ gap/silence OK\n", size);
    free(memory);
#endif
    return 0;
}
