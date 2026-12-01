/*
 * Copyright (C) 2026 Belousov Oleg aka R1CBU
 *
 * This file is part of PortaPack.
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

#include "receiver.h"
#include <dmr/phy.h>

struct dmr_phy_rx* portaos_dmr_init(void* storage, size_t size,
    void (*callback)(void*, const dmr_burst_t*), void* context) {
    const dmr_phy_rx_config_t config = {
        .burst_callback = callback, .callback_context = context, .track_timeslots = 1};
    return dmr_phy_rx_init(storage, size, &config);
}
void portaos_dmr_reset(struct dmr_phy_rx* rx) { dmr_phy_rx_reset(rx); }
void portaos_dmr_sample(struct dmr_phy_rx* rx, int16_t i, int16_t q) {
    const float complex sample = (float)i + I * (float)q;
    dmr_phy_rx_process(rx, &sample, 1);
}
