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

#pragma once

extern "C" {
#include "phy/include/dmr/embedded.h"
}

namespace portaos::dmr {

// One selected relative TDMA phase. Caller advances time in 19.2 kHz samples
// and resets together with frontend/PHY on retune or dropped IQ.

class CallInfo {
  public:
    static constexpr unsigned Timeout = 9600;
    void                      reset();
    void                      advance(unsigned samples);
    // True only for an accepted voice burst without known EMB privacy.

    bool                      process(const dmr_burst_t &burst);

    uint32_t source = 0, destination = 0;
    int      color_code = -1;
    unsigned phase = 0;
    bool     valid = false, private_call = false, privacy = false;

  private:
    void clear_ids();
    void boundary();
    void color(unsigned cc);
    void accept(const uint8_t *lc);

    dmr_embedded_lc_decoder_t decoder_ {};
    uint64_t                  last_ = 0;
    unsigned                  age_ = Timeout;
    bool                      have_last_ = false;
};

}
