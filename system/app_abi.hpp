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

#pragma once

#include <cstdint>
#include "dsp_abi.hpp"

namespace lacon {

class Object;
class Group;
class Style;
}

namespace portaos::app {

// ABI 2: same-build C++ objects, M0 AAPCS soft-float, privileged entry on PSP.

constexpr uint32_t Abi = 2, MinimumStack = 2048;

struct Styles {
    const lacon::Style *screen, *title, *small, *button, *focus, *pressed, *row;
};

// Root/group/styles are borrowed from the kernel. Widgets use the kernel's
// new/delete and must belong to root's tree. Never delete root/group/styles.
// pump dispatches input synchronously into app callbacks, refreshes, and yields.
// close must run outside dispatch, before app callback contexts/styles die.
// After close, no GUI calls are allowed; independent resources are app-owned.

struct Gui {
    lacon::Object *root;
    lacon::Group  *group;
    const Styles  *styles;
    void          *cookie;
    bool           (*pump)(void *);
    void           (*close)(void *);
};

struct Context {
    uint32_t   abi, size, stack_begin, stack_end;
    const Gui *gui;
    bool       (*m4_ping)(uint32_t);
    bool       (*dsp_status)(portaos::DspStatus *);

    // Call after the first successful GUI pump; repeat only after M4 parks.
    // mode 0=self-test; mode 1 enables prepared RF/ADC before M4 Start.

    bool    (*dsp_start)(void *, uint32_t mode);
    void   *dsp_cookie;
    int32_t (*audio_prepare)();
    bool    (*audio_volume)(uint32_t level);

    // Pre-r6 100..1000 MHz RX tuning; leaves MAX standby and ADC shutdown.
    // Requires compatible CPLD; does not prove PLL lock or live IQ.
    // Cleanup follows M4 park; call only before DSP Start.

    int32_t (*rf_prepare)(uint32_t frequency, uint32_t lna_db, uint32_t vga_db) = nullptr;

    // Stop/park M4, then power down RF. Codec stays available for next mode.

    bool (*dsp_stop)() = nullptr;

    // Live RX retune: keep DMA running, then reset DMR/PCM with M4 ACK.
    // Caller mutes audio first; on failure must Stop before releasing RF/RAM.

    int32_t (*rf_retune)(uint32_t frequency, uint32_t lna_db, uint32_t vga_db) = nullptr;
};

static_assert(sizeof(Context) == 16 + 10 * sizeof(void *));

// Declare after objects borrowed by widgets: cleanup then precedes their death.

class GuiScope {
  public:
    explicit GuiScope(const Gui &gui) noexcept
        : gui_(gui) {
    }

    ~GuiScope() noexcept {
        gui_.close(gui_.cookie);
    }

    GuiScope(const GuiScope &) = delete;
    GuiScope &operator=(const GuiScope &) = delete;

  private:
    const Gui &gui_;
};

// App preserves CONTROL/MSP, clock/IRQ configuration. No app pointers
// may survive return. Faults are fatal; this is not an isolation boundary.

extern "C" int32_t portaos_app_call(uint32_t entry, uint32_t stack_top, const Context *context) noexcept;

}
