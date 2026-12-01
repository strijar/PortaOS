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

#include "call_info.hpp"

extern "C" {
#include "phy/include/dmr/data.h"
}

namespace portaos::dmr {

void CallInfo::clear_ids() {
    source = destination = 0;
    valid = private_call = false;
}

void CallInfo::boundary() {
    dmr_embedded_lc_decoder_reset(&decoder_);
}

void CallInfo::reset() {
    *this = {};
}

void CallInfo::advance(unsigned samples) {
    if (samples >= Timeout - age_) {
        reset();
        return;
    }

    age_ += samples;
}

void CallInfo::color(unsigned cc) {
    if (color_code != int(cc)) {
        clear_ids();
        boundary();
    }

    color_code = int(cc);
}

void CallInfo::accept(const uint8_t *lc) {
    const unsigned flco = lc[0] & 0x3f;

    clear_ids();

    // Only checksum-validated standard group/private LC has these ID fields.

    if ((lc[0] & 0x80) || lc[1] != 0 || (flco != 0 && flco != 3))
        return;

    destination = (uint32_t(lc[3]) << 16) | (uint32_t(lc[4]) << 8) | lc[5];
    source = (uint32_t(lc[6]) << 16) | (uint32_t(lc[7]) << 8) | lc[8];
    private_call = flco == 3;
    valid = true;
}

bool CallInfo::process(const dmr_burst_t &burst) {
    if (burst.timeslot < 1 || burst.timeslot > 2 || (phase && phase != burst.timeslot))
        return false;

    if (burst.has_sync && unsigned(burst.sync_kind) >= DMR_SYNC_KIND_COUNT)
        return false;

    if (have_last_ && burst.first_sample_index <= last_)
        return false;

    // Selected bursts are 1152 samples apart. Allow timing drift; a missing
    // selected burst is near 2304 samples, beyond the midpoint.

    if (have_last_ && burst.first_sample_index - last_ > 1728) {
        clear_ids();
        boundary();
    }

    const bool voice_sync = burst.has_sync &&
                            (burst.sync_kind == DMR_SYNC_BS_VOICE || burst.sync_kind == DMR_SYNC_MS_VOICE);

    if (!phase && !burst.has_sync)
        return false;

    if (burst.has_sync && !voice_sync) {
        uint8_t  lc[9];
        unsigned cc, type;

        clear_ids();
        boundary();

        if (!dmr_full_lc_decode(&burst, lc, &cc, &type)) {
            color_code = -1;
            return false;
        }

        if (type == DMR_DATA_TYPE_TERMINATOR_LC) {
            reset();
            return false;
        }

        color(cc);

        if (!privacy)
            accept(lc);
    } else if (voice_sync) {
        boundary();
    } else {
        dmr_emb_t emb;

        if (!dmr_emb_decode(&burst, &emb)) {
            color_code = -1;
            clear_ids();
            boundary();
            return false;
        }

        color(emb.color_code);

        if (emb.privacy != privacy) {
            clear_ids();
            boundary();
        }

        privacy = emb.privacy != 0;

        if (privacy) {
            clear_ids();
            boundary();
        } else {
            dmr_embedded_lc_t lc;
            const bool        final = emb.lcss == 2;
            const bool        ordered = emb.lcss == 1 || emb.lcss == 0 ||
                                 (emb.lcss == 3 && (decoder_.state == 1 || decoder_.state == 2)) ||
                                 (final && decoder_.state == 3);

            if (!ordered)
                clear_ids();

            if (dmr_embedded_lc_decoder_process(&decoder_, &emb, &lc))
                accept(lc.data);
            else if (final)
                clear_ids();
        }
    }

    phase = burst.timeslot;
    last_ = burst.first_sample_index;
    have_last_ = true;
    age_ = 0;
    return (!burst.has_sync || voice_sync) && !privacy;
}

}
