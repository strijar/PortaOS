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

#ifndef DMR_PHY_MATCHED_FILTER_H
#define DMR_PHY_MATCHED_FILTER_H

#include <stdbool.h>
#include <stddef.h>
#include <dsp/filtering_functions.h>

enum {
    DMR_MATCHED_FILTER_DELAY_SYMBOLS = 4
};

typedef struct {
    arm_fir_instance_f32 fir;
    float                history[41];
} dmr_matched_filter_t;

bool dmr_matched_filter_init_with_delay(dmr_matched_filter_t *filter, unsigned int delay_symbols);
void dmr_matched_filter_reset(dmr_matched_filter_t *filter);

/* Input and output may point to the same buffer. */

void dmr_matched_filter_process(dmr_matched_filter_t *filter, const float *input, size_t count, float *output);

#endif
