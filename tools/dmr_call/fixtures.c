/* Host-only fixture generation with the external libdmr encoders; no RF. */
#include <dmr/data.h>
#include <dmr/embedded.h>
#include <assert.h>
#include <stdio.h>

static void output(const dmr_burst_t* b) {
    printf("{");
    for (unsigned j = 0; j < 33; ++j) printf("0x%02x,", b->data[j]);
    printf("},\n");
}

int main(void) {
    uint8_t lc[9] = {0, 0, 0, 0, 0, 9, 0x26, 0x28, 0x55};
    dmr_burst_t b;
    puts("#pragma once\n#include <cstdint>\nstatic const uint8_t headers[][33] = {");
    for (unsigned n = 0; n < 6; ++n) {
        lc[0] = n == 1 ? 3 : n == 2 ? 0x80 : n == 3 ? 5 : 0;
        lc[1] = n == 4 ? 1 : 0;
        assert(dmr_full_lc_encode(&b, lc, 3, n == 5 ? 2 : 1, DMR_SYNC_BS_DATA));
        output(&b);
    }
    puts("};\nstatic const uint8_t embedded[][4][33] = {");
    lc[1] = 0;
    for (unsigned n = 0; n < 4; ++n) {
        dmr_emb_t fragments[4];
        lc[0] = n == 1 ? 3 : 0;
        assert(dmr_embedded_lc_encode(lc, n == 3 ? 4 : 3, n == 2, fragments));
        puts("{");
        for (unsigned j = 0; j < 4; ++j) {
            b = (dmr_burst_t){0};
            assert(dmr_emb_encode(&b, &fragments[j]));
            output(&b);
        }
        puts("},");
    }
    puts("};");
}
