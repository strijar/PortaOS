/*
 * Copyright (C) 2026 Belousov Oleg aka R1CBU
 *
 * This file is part of PortaOS.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2, or (at your option)
 * any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; see the file COPYING.  If not, write to
 * the Free Software Foundation, Inc., 51 Franklin Street,
 * Boston, MA 02110-1301, USA.
 */

#include "phy/matched_filter.h"
#include <string.h>
#include "rrc_taps.inc"

bool dmr_matched_filter_init_with_delay(dmr_matched_filter_t *filter, unsigned int delay_symbols) {
    if (delay_symbols < 3 || delay_symbols > 5)
        return false;

    /* CMSIS stores coefficients in reverse time order. These RRC taps are
     * symmetric, so the existing tables already have the required order. */

    filter->fir.pCoeffs = delay_symbols == 3 ? rrc_3 : delay_symbols == 4 ? rrc_4
                                                                          : rrc_5;
    filter->fir.numTaps = 8 * delay_symbols + 1;
    filter->fir.pState = filter->history;
    dmr_matched_filter_reset(filter);

    return true;
}

void dmr_matched_filter_reset(dmr_matched_filter_t *filter) {
    memset(filter->history, 0, sizeof(filter->history));
}

void dmr_matched_filter_process(dmr_matched_filter_t *filter, const float *input, size_t count, float *output) {
    /* The PHY consumes one sample at a time. Keep that timing and a state
     * buffer of numTaps + blockSize - 1 (at most 41 floats), including when
     * a caller supplies a larger chunk or uses the same input/output buffer. */

    for (size_t i = 0; i < count; ++i)
        arm_fir_f32(&filter->fir, input + i, output + i, 1);
}
