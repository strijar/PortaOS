/* Numerical contract for the streaming FM discriminator, host and M4. */

#include "phy/discriminator.h"
#include <float.h>
#include <math.h>
#include <stdint.h>

static int compare(float actual, double expected, float *maximum) {
    double error = fabs((double) actual - expected);

    if (!(error <= 0.01))
        return 1;

    if (error > *maximum)
        *maximum = (float) error;
    return 0;
}

int discriminator_check(float *maximum) {
    dmr_discriminator_t state;
    float               output[8];
    const double        scale = 19200.0 / 6.28318530717958647692;
    uint32_t            random = 1;
    float complex       previous = 1.0f;

    *maximum = 0;
    dmr_discriminator_reset(&state);

    if (dmr_discriminator_process(&state, &previous, 1, output))
        return 1;

    /* Full IQ16 range and all quadrants; double products/atan2 are independent
     * of the implementation's float complex multiply and CMSIS approximation. */

    for (unsigned n = 0; n < 8192; ++n) {
        random = random * 1664525u + 1013904223u;

        float real = (int32_t) (random >> 16) - 32768;

        random = random * 1664525u + 1013904223u;

        float imag = (int32_t) (random >> 16) - 32768;

        if (real == 0 && imag == 0)
            real = 1;

        float complex current = CMPLXF(real, imag);
        double        x = (double) real * crealf(previous) + (double) imag * cimagf(previous);
        double        y = (double) imag * crealf(previous) - (double) real * cimagf(previous);

        if (dmr_discriminator_process(&state, &current, 1, output) != 1 ||
            compare(output[0], atan2(y, x) * scale, maximum))
            return 2;

        previous = current;
    }

    /* Axes, branch cut and its immediate neighbors, tiny/huge amplitudes.
     * Compare extreme float products to the original cargf contract, including
     * underflow to signed zeros and overflow to infinity/NaN. */

    const float complex points[] = {
        CMPLXF(1, 0),
        CMPLXF(1, -0.0f),
        CMPLXF(-1, 0),
        CMPLXF(-1, -0.0f),
        CMPLXF(0, 1),
        CMPLXF(0, -1),
        CMPLXF(-32768, 1),
        CMPLXF(-32768, -1),
        CMPLXF(1e-30f, 1e-30f),
        CMPLXF(-1e-30f, 1e-30f),
        CMPLXF(FLT_MAX, FLT_MAX),
        CMPLXF(FLT_MAX, -FLT_MAX)
    };

    for (unsigned i = 0; i < sizeof(points) / sizeof(*points); ++i) {
        for (unsigned j = 0; j < sizeof(points) / sizeof(*points); ++j) {
            float complex pair[] = { points[i], points[j] };
            float         expected = cargf(pair[1] * conjf(pair[0])) * 19200.0f / 6.28318530717958647692f;

            dmr_discriminator_reset(&state);

            if (dmr_discriminator_process(&state, pair, 2, output) != 1)
                return 3;

            if (isnan(expected)) {
                if (!isnan(output[0]))
                    return 4;
            } else if (compare(output[0], expected, maximum))
                return 5;
        }
    }

    /* Zero/non-finite IQ breaks history; the next valid point emits nothing. */

    const float complex gaps[] = { CMPLXF(0, 0), CMPLXF(NAN, 1), CMPLXF(1, INFINITY) };

    for (unsigned i = 0; i < sizeof(gaps) / sizeof(*gaps); ++i) {
        float complex input[] = { 1, I, gaps[i], 1, -I };

        dmr_discriminator_reset(&state);

        if (dmr_discriminator_process(&state, input, 5, output) != 2 ||
            compare(output[0], 4800, maximum) || compare(output[1], -4800, maximum))
            return 6;

        dmr_discriminator_reset(&state);

        if (dmr_discriminator_process(&state, input, 0, output) ||
            dmr_discriminator_process(&state, input, 1, output))
            return 7;
    }

    return 0;
}

#ifdef DISCRIMINATOR_HOST
#include <stdio.h>

int main(void) {
    float maximum;
    int   result = discriminator_check(&maximum);

    printf("Discriminator: result=%d, max error %.9f Hz (limit 0.01 Hz)\n", result, maximum);
    return result;
}

#endif
