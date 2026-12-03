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
#include "widgets/spinbox.hpp"
#include "core/group.hpp"
#include <new>

namespace {

enum class Action { None,
                    Receive,
                    Tune };

// Status values fit a small stack buffer; no printf dependency in the app ABI.

char *number(char *out, uint32_t value) noexcept {
    char     digits[10];
    unsigned count = 0;

    do {
        digits[count++] = '0' + value % 10;
        value /= 10;
    } while (value);

    while (count)
        *out++ = digits[--count];

    *out = 0;
    return out;
}

bool diagnostic(lacon::Label &label, const char *stage, int32_t result) noexcept {
    char  text[64];
    char *out = text;

    while (*stage)
        *out++ = *stage++;

    if (result < 0)
        *out++ = '-';

    number(out, result < 0 ? 0u - uint32_t(result) : uint32_t(result));
    return label.set_text(text);
}

struct Call {
    uint32_t source = 0, destination = 0;
    int32_t  color_code = -1;

    bool valid() const noexcept {
        return color_code >= 0;
    }

    bool operator==(const Call &other) const noexcept {
        return source == other.source && destination == other.destination && color_code == other.color_code;
    }
};

bool changed_text(lacon::Label &label, const char *text) noexcept {
    const char *previous = label.text();
    const char *next = text;

    while (*previous && *previous == *next) {
        ++previous;
        ++next;
    }

    return *previous == *next || label.set_text(text);
}

bool call_status(lacon::Label &label, const Call &call) noexcept {
    if (!call.valid())
        return changed_text(label, "");

    char  text[40] = "CC:";
    char *out = number(text + 3, uint32_t(call.color_code));

    *out++ = ' ';
    out = number(out, call.source);
    *out++ = ' ';
    *out++ = '-';
    *out++ = '>';
    *out++ = ' ';
    number(out, call.destination);

    return changed_text(label, text);
}

struct History {
    lacon::Label *rows[5] {};
    Call          completed[5] {}, pending {};
    bool          active = false, displayed = false;

    bool finish() noexcept {
        if (pending.valid() && !(pending == completed[0])) {
            for (unsigned i = 4; i; --i)
                completed[i] = completed[i - 1];

            completed[0] = pending;
        }

        active = displayed = false;
        pending = {};

        // Only called after call end/reset. Skip unchanged text before calling Lacon.

        for (unsigned i = 0; i < 5; ++i) {
            if (!call_status(*rows[i], completed[i]))
                return false;
        }

        return true;
    }

    bool update(const portaos::RxSignalling &signal) noexcept {
        if (!(signal.flags & portaos::RxCallActive))
            return !active || finish();

        active = true;

        if (!(signal.flags & 4) || signal.color_code < 0)
            return true;

        pending = { signal.source, signal.destination, signal.color_code };

        // IDs may arrive in embedded LC after voice starts. Draw once when known;
        // retain later corrections in RAM until the call has ended.

        if (displayed)
            return true;

        displayed = true;
        return call_status(*rows[0], pending);
    }
};

bool registers(lacon::Label &label, const uint32_t *values) noexcept {
    char text[] = "M4 fatal: reset required\nC 00000000\nP 00000000\nL 00000000\nX 00000000";

    for (unsigned field = 0; field < 4; ++field)
        for (unsigned digit = 0; digit < 8; ++digit)
            text[24 + field * 11 + 2 + digit] = "0123456789abcdef"[(values[field] >> (28 - digit * 4)) & 15];

    return label.set_text(text);
}

struct View {
    const portaos::app::Context *context;
    lacon::Slider               *slider;
    Action                       action = Action::Receive;
    bool                         done = false, failed = false, audio_ready = false;

    void exit(lacon::Event &) noexcept {
        done = true;
    }

    void frequency_changed(lacon::Event &) noexcept {
        if (action == Action::None)
            action = Action::Tune;
    }

    void volume(lacon::Event &) noexcept {
        failed = audio_ready && !context->audio_volume(slider->value());
    }
};

}

extern "C" int32_t app_entry(const portaos::app::Context *context) {
    if (!context || context->abi != portaos::app::Abi || context->size != sizeof(*context) ||
        !context->gui || !context->dsp_status || !context->dsp_start || !context->dsp_stop ||
        !context->rf_prepare || !context->rf_retune || !context->audio_prepare || !context->audio_volume)
        return -1;

    const auto            &gui = *context->gui;
    const auto            &styles = *gui.styles;
    View                   view { context, nullptr };
    portaos::app::GuiScope cleanup(gui);
    auto                  *status = new (std::nothrow) lacon::Label(gui.root);
    auto                  *frequency_label = new (std::nothrow) lacon::Label(gui.root);
    auto                  *frequency = new (std::nothrow) lacon::Spinbox(gui.root);
    auto                  *volume_label = new (std::nothrow) lacon::Label(gui.root);
    auto                  *slider = new (std::nothrow) lacon::Slider(gui.root);
    auto                  *exit = new (std::nothrow) lacon::Button(gui.root);

    if (!status || !frequency_label || !frequency || !volume_label || !slider || !exit)
        return -2;

    view.slider = slider;
    slider->set_range(0, 10);
    slider->set_value(7);

    const auto *font = static_cast<const lacon::Font *>(frequency->style_value(lacon::StyleProperty::TextFont).pointer);

    if (!font)
        return -2;

    const int32_t field_height = font->line_height();
    const int32_t track_height = field_height / 2;
    History       history;

    history.rows[0] = status;

    for (unsigned i = 1; i < 5; ++i) {
        auto *row = new (std::nothrow) lacon::Label(gui.root);

        history.rows[i] = row;

        if (!row || !row->add_style(*styles.small) || !row->set_position(8, 8 + 2 * (field_height + 12) + i * 18) ||
            !row->set_size(224, 18))
            return -2;
    }

    if (!status->set_position(8, 8 + 2 * (field_height + 12)) || !status->set_size(224, 18) || !status->set_text("Starting RX...") || !status->add_style(*styles.small) ||
        !frequency_label->set_position(8, 8) || !frequency_label->set_size(72, field_height) || !frequency_label->set_text("RX MHz:") ||
        !frequency->set_digit_format(10, 4) || !frequency->set_range(100000000, 1000000000) || !frequency->set_value(433500000) || !frequency->set_step(10000) ||
        !frequency->set_position(88, 8) || !frequency->set_size(144, field_height) || !frequency->add_style(*styles.row) ||
        !frequency->add_style(*styles.focus, { lacon::Part::Cursor, lacon::State::Default }) ||
        !frequency->set_local_style(lacon::StyleProperty::BgOpacity, 255, { lacon::Part::Cursor, lacon::State::Default }) ||
        !volume_label->set_position(8, 8 + field_height + 12) || !volume_label->set_size(72, field_height) || !volume_label->set_text("Volume") ||
        !slider->set_position(88, 8 + field_height + 12 + (field_height - track_height) / 2) || !slider->set_size(144, track_height) || !slider->add_style(*styles.row) ||
        !slider->add_style(*styles.focus, { lacon::Part::Main, lacon::State::Focused }) ||
        !slider->add_style(*styles.pressed, { lacon::Part::Indicator, lacon::State::Default }) ||
        !slider->add_style(*styles.focus, { lacon::Part::Knob, lacon::State::Default }) ||
        !slider->add_style(*styles.row, { lacon::Part::Knob, lacon::State::Focused }) ||
        !slider->add_style(*styles.pressed, { lacon::Part::Knob, lacon::State::Pressed }))
        return -2;

    // Geometry from lacon/examples/slider; colors use the shared Brass styles.

    const lacon::Part parts[] = { lacon::Part::Main, lacon::Part::Indicator, lacon::Part::Knob };

    for (const auto part : parts) {
        const lacon::StyleSelector selector { part, lacon::State::Default };

        if (!slider->set_local_style(lacon::StyleProperty::BgOpacity, 255, selector) ||
            !slider->set_local_style(lacon::StyleProperty::Radius, lacon::coord_max, selector))
            return -2;
    }

    const lacon::StyleProperty sides[] = { lacon::StyleProperty::PadLeft, lacon::StyleProperty::PadRight, lacon::StyleProperty::PadTop, lacon::StyleProperty::PadBottom };

    for (const auto side : sides) {
        // Split the original 10 px expansion in half on the integer pixel grid.

        const int32_t padding = side == lacon::StyleProperty::PadLeft || side == lacon::StyleProperty::PadTop ? 2 : 3;

        if (!slider->set_local_style(side, padding, { lacon::Part::Knob, lacon::State::Default }))
            return -2;
    }

    auto *caption = new (std::nothrow) lacon::Label(exit);

    if (!caption || !exit->set_position(8, 280) || !exit->set_size(224, 30) ||
        !exit->add_style(*styles.button) || !exit->add_style(*styles.focus, { lacon::Part::Main, lacon::State::Focused }) ||
        !exit->add_style(*styles.pressed, { lacon::Part::Main, lacon::State::Pressed }) ||
        !caption->set_position(4, 4) || !caption->set_size(216, 22) || !caption->set_text("Exit"))
        return -2;

    if (!exit->add_event_handler<&View::exit>(lacon::EventCode::Clicked, &view) ||
        !frequency->add_event_handler<&View::frequency_changed>(lacon::EventCode::ValueChanged, &view) ||
        !slider->add_event_handler<&View::volume>(lacon::EventCode::ValueChanged, &view) ||
        !gui.group->add(*frequency) || !gui.group->add(*slider) ||
        !gui.group->add(*exit) || !gui.group->focus(*frequency))
        return -2;

    // First synchronous LCD flush completes before codec setup or M4 Start.

    if (!gui.pump(gui.cookie))
        return -4;

    if (view.done)
        return 0;

    const int32_t codec = context->audio_prepare();
    const bool    ready = codec > 0 && context->audio_volume(slider->value());

    view.audio_ready = ready;

    if (!ready && !diagnostic(*status, "Audio setup: ", codec > 0 ? -3 : codec))
        return -2;

    bool     started = false;
    uint32_t active_frequency = 0;

    for (;;) {
        portaos::DspStatus observed {};

        if (started && !context->dsp_status(&observed))
            return -3;

        if (started && observed.result == portaos::DspFatal) {
            context->audio_volume(0);
            view.audio_ready = false;

            for (unsigned i = 1; i < 5; ++i) {
                if (!history.rows[i]->set_text(""))
                    return -2;
            }

            if (!status->set_size(224, 100) || !registers(*status, observed.audio))
                return -2;

            // M4 has not parked. Keep app RAM alive and show the snapshot;
            // Exit cannot safely unload a faulted DMA/IRQ owner.

            for (;;) {
                if (!gui.pump(gui.cookie))
                    return -4;
            }
        }

        if (view.done)
            break;

        if (view.failed)
            return -5;

        // Start ACK precedes RX DMA setup. Keep the latest frequency pending
        // until the first IQ block proves the live path is ready.

        if (ready && view.action == Action::Tune && (!started || observed.frames)) {
            view.action = Action::None;

            const uint32_t next_frequency = frequency->value();

            if (started && next_frequency != active_frequency) {
                if (!context->audio_volume(0))
                    return -5;

                const int32_t result = context->rf_retune(next_frequency, 24, 32);

                if (!history.finish())
                    return -2;

                if (result) {
                    if (!context->dsp_stop())
                        return -5;

                    started = false;

                    if (!diagnostic(*status, "RX tune: ", result))
                        return -2;
                } else {
                    active_frequency = next_frequency;

                    if (!context->audio_volume(slider->value()))
                        return -5;
                }
            }
        }

        if (ready && view.action == Action::Receive) {
            // Park before initial RF setup; live tuning above keeps DMA running.

            if (!context->audio_volume(0) || !context->dsp_stop())
                return -5;

            if (!status->set_text("RF setup...") || !gui.pump(gui.cookie))
                return -4;

            if (view.done)
                break;

            active_frequency = frequency->value();
            view.action = Action::None;

            const int32_t rf = context->rf_prepare(active_frequency, 24, 32);

            if (rf < 0) {
                if (!context->dsp_stop() || !diagnostic(*status, "RF prepare: ", rf))
                    return -5;
            } else if (!context->audio_volume(slider->value())) {
                return -5;
            } else if (!context->dsp_start(context->dsp_cookie, 1)) {
                if (!context->audio_volume(0) || !context->dsp_stop() || !status->set_text("DSP/RF start failed"))
                    return -5;
            } else {
                started = true;

                if (!history.finish())
                    return -2;
            }
        }

        if (started) {
            portaos::DspStatus dsp {};

            if (!context->dsp_status(&dsp))
                return -3;

            if (!dsp.running) {
                if (!context->audio_volume(0) || !context->dsp_stop())
                    return -5;

                started = false;

                if (!history.finish() || !diagnostic(*status, "RX stopped: ", dsp.result))
                    return -2;
            } else if (!history.update(dsp.signalling)) {
                return -2;
            }
        }

        if (!gui.pump(gui.cookie))
            return -4;
    }

    // Launcher also stops/parks on every early return before reclaiming app RAM.

    return ready ? 0 : -5;
}
