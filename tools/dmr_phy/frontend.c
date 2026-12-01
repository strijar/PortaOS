/* Host-only conversion of local HackRF fixtures using their original frontend.
 * This is not the 2.4576 MHz Mayhem/M4 decimator chain. */
#include "hackrf_frontend.h"
#include <assert.h>
#include <stdio.h>

int main(int argc, char **argv) {
    assert(argc == 3);
    FILE *input = fopen(argv[1], "rb"), *output = fopen(argv[2], "wb");
    assert(input && output);
    dmr_hackrf_frontend_t *frontend = dmr_hackrf_frontend_create(2000000, 18750, 0);
    assert(frontend);
    int8_t raw[8192];
    float complex iq[4096];
    size_t bytes;
    while ((bytes = fread(raw, 1, sizeof(raw), input)) != 0) {
        assert(bytes % 2 == 0);
        size_t count = dmr_hackrf_frontend_process(frontend, raw, bytes / 2,
                                                  iq, 4096);
        assert(count != SIZE_MAX && count <= 4096);
        assert(fwrite(iq, sizeof(*iq), count, output) == count);
    }
    assert(!ferror(input));
    dmr_hackrf_frontend_destroy(frontend);
    assert(fclose(input) == 0 && fclose(output) == 0);
    return 0;
}
