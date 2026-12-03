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
#include "widgets/button.hpp"
#include "widgets/slider.hpp"
#include "core/group.hpp"
#include <new>

using Init = void (*)();
extern "C" Init   __init_array_start[], __init_array_end[], __fini_array_start[], __fini_array_end[];

namespace {

volatile uint32_t initialized = 0x13579bdf;
volatile uint32_t constructed;
volatile uint32_t destroyed;
volatile uint32_t local_destroyed;

struct Initialize {
    Initialize() {
        constructed = 7;
    }
};

Initialize initialize;

struct Local {
    ~Local() {
        local_destroyed = 11;
    }
};

__attribute__((destructor)) void finish() {
    destroyed = 13;
}

struct Hello {
    lacon::Label  *value = nullptr;
    lacon::Slider *slider = nullptr;
    bool           done = false, failed = false;

    void changed(lacon::Event &) noexcept {
        char text[] = "Value: 0";

        text[7] += slider->value();
        failed = !value->set_text(text);
    }

    void exit(lacon::Event &) noexcept {
        done = true;
    }
};

bool show(const portaos::app::Gui &gui) {
    Hello                  state;
    portaos::app::GuiScope cleanup(gui);
    const auto            &styles = *gui.styles;
    auto                  *title = new (std::nothrow) lacon::Label(gui.root);
    auto                  *hint = new (std::nothrow) lacon::Label(gui.root);
    auto                  *value = new (std::nothrow) lacon::Label(gui.root);
    auto                  *slider = new (std::nothrow) lacon::Slider(gui.root);
    auto                  *exit = new (std::nothrow) lacon::Button(gui.root);

    if (!title || !hint || !value || !slider || !exit)
        return false;

    auto *caption = new (std::nothrow) lacon::Label(exit);

    state.value = value;
    state.slider = slider;
    slider->set_range(0, 9);

    if (!caption || !title->set_position(8, 8) || !title->set_size(224, 24) || !title->set_text("Hello M0 / 200 MHz") ||
        !title->add_style(*styles.title) || !hint->set_position(8, 40) || !hint->set_size(224, 36) ||
        !hint->set_text("M4 link OK\nUp/Down: slider") || !hint->add_style(*styles.small) ||
        !value->set_position(8, 84) || !value->set_size(224, 24) || !value->set_text("Value: 0") ||
        !slider->set_position(12, 124) || !slider->set_size(216, 24) || !slider->add_style(*styles.row) ||
        !slider->add_style(*styles.focus, { lacon::Part::Main, lacon::State::Focused }) ||
        !slider->add_style(*styles.pressed, { lacon::Part::Indicator, lacon::State::Default }) ||
        !slider->add_style(*styles.button, { lacon::Part::Knob, lacon::State::Default }) ||
        !exit->set_position(76, 282) || !exit->set_size(88, 30) || !exit->add_style(*styles.button) ||
        !exit->add_style(*styles.focus, { lacon::Part::Main, lacon::State::Focused }) ||
        !exit->add_style(*styles.pressed, { lacon::Part::Main, lacon::State::Pressed }) ||
        !caption->set_position(4, 4) || !caption->set_size(80, 22) || !caption->set_text("Exit"))
        return false;

    if (!slider->add_event_handler<&Hello::changed>(lacon::EventCode::ValueChanged, &state) ||
        !exit->add_event_handler<&Hello::exit>(lacon::EventCode::Clicked, &state) ||
        !gui.group->add(*slider) || !gui.group->add(*exit) || !gui.group->focus(*slider))
        return false;

    while (!state.done && !state.failed)
        if (!gui.pump(gui.cookie))
            return false;

    return !state.failed;
}

}

// Loader already copied data and zeroed BSS. This entry is the app startup;
// it owns initialization and cleanup before returning to the kernel.

extern "C" int32_t app_entry(const portaos::app::Context *context) {
    uint32_t control, psp, msp;

    asm volatile("mrs %0, control\n mrs %1, psp\n mrs %2, msp" : "=r"(control), "=r"(psp), "=r"(msp));

    if (!context || context->abi != portaos::app::Abi || context->size != sizeof(*context) || !context->gui)
        return -1;

    if ((control & 3) != 2 || (psp & 7) || psp < context->stack_begin || psp >= context->stack_end ||
        msp < 0x20006000 || msp > 0x20008000)
        return -2;

    if (initialized != 0x13579bdf || constructed || destroyed || local_destroyed)
        return -3;

    for (Init *p = __init_array_start; p != __init_array_end; ++p)
        (*p)();

    {
        Local local;

        if (((*reinterpret_cast<volatile uint32_t *>(0xe000ed00) >> 4) & 0xfff) != 0xc20 ||
            !context->m4_ping || !context->m4_ping(0x48454c4f))
            return -4;
    }

    if (!show(*context->gui))
        return -6;

    for (Init *p = __fini_array_end; p != __fini_array_start;)
        (*--p)();

    if (constructed != 7 || destroyed != 13 || local_destroyed != 11)
        return -5;

    return 0;
}
