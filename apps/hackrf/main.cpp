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

#include "system/app_abi.hpp"
#include "widgets/label.hpp"
#include <new>

extern "C" [[noreturn]] void hackrf_handoff();

extern "C" int32_t app_entry(const portaos::app::Context *context) {
    if (!context || context->abi != portaos::app::Abi || context->size != sizeof(*context) ||
        !context->gui || !context->dsp_stop || !context->dsp_status)
        return -1;

    const auto *vectors = reinterpret_cast<const uint32_t *>(0x10000000);

    // Upstream RAM ELF is linked at the M4 shadow alias (0). The packer
    // checks the complete image; check the critical reset state here too.

    if ((vectors[0] & 7) || vectors[0] < 0x10086000 || vectors[0] > 0x10088000 ||
        !(vectors[1] & 1) || vectors[1] < 0x401 || vectors[1] >= 0x10000)
        return -2;

    // Loader only enters apps after M4 park; repeat the handshake before
    // handing its memory/interrupts to standalone firmware. No DSP Start.

    if (!context->dsp_stop())
        return -3;

    portaos::DspStatus status {};

    if (!context->dsp_status(&status) || status.running)
        return -3;

    {
        const auto            &gui = *context->gui;
        portaos::app::GuiScope cleanup(gui);
        auto                  *label = new (std::nothrow) lacon::Label(gui.root);

        if (!label || !label->set_position(8, 8) || !label->set_size(224, 90) ||
            !label->set_text("Starting HackRF USB\nReset to return") || !gui.pump(gui.cookie))
            return -4;
    }

    // SD/FAT is already closed by the loader. Audio was shut down when the
    // previous app returned, and dsp_stop above also shuts down RF.
    // M0 resets itself before HackRF overwrites its kernel/heap/stack banks.

    hackrf_handoff();
}
