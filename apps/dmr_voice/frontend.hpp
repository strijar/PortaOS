/*
 * Copyright (C) 2014 Jared Boone, ShareBrained Technology, Inc.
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

#include <cstddef>
#include <cstdint>

namespace portaos::dmr {

struct IQ8 {
    int8_t i, q;
};

struct IQ16 {
    int16_t i, q;
};

static_assert(sizeof(IQ8) == 2 && sizeof(IQ16) == 4);

// Fixed Mayhem DMR chain: Fs/4 down, /8, /8, /2. No heap or hidden state.
// Each call consumes exactly 128 IQ8 samples at 2457600 Hz and returns
// one IQ16 sample at 19200 Hz. Reset after a gap or retune, before new IQ.

class Frontend {
  public:
    static constexpr size_t InputCount = 128;
    void                    reset();
    IQ16                    process(const IQ8 *block);

  private:
    uint32_t first_[16] {};
    uint32_t second_[24] {};
    uint32_t channel_[64] {};
    unsigned head_ = 0;
};

static_assert(sizeof(Frontend) == 420);

}
