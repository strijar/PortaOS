#include "system/app_abi.hpp"
#include "widgets/label.hpp"
#include "widgets/button.hpp"
#include "widgets/slider.hpp"
#include "widgets/spinbox.hpp"
#include "core/group.hpp"
#include <new>

namespace {

enum class Action { None,
                    Test,
                    Receive,
                    Stop };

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

bool counters(lacon::Label &label, uint32_t, const portaos::DspStatus &dsp) noexcept {
    char       text[192] = "IQ ";
    char      *out = number(text + 3, dsp.frames);
    const auto append = [&out](const char *caption, uint32_t value) {
        while (*caption)
            *out++ = *caption++;

        out = number(out, value);
    };
    const auto &signal = dsp.signalling;

    append(" L ", dsp.checksum);
    append("\nSync V ", signal.voice_sync);
    append(" D ", signal.data_sync);
    append("\nB ", signal.bursts);
    append(" P ", signal.flags & 3);

    if (signal.color_code < 0) {
        const char *unknown = " CC ?";

        while (*unknown)
            *out++ = *unknown++;

        *out = 0;
    } else
        append(" CC ", uint32_t(signal.color_code));

    if (signal.flags & 4) {
        append("\n", signal.source);
        append(" > ", signal.destination);
    } else {
        const char *unknown = "\nLC IDs: ?";

        while (*unknown)
            *out++ = *unknown++;

        *out = 0;
    }

    return label.set_text(text);
}

bool audio_counters(lacon::Label &label, const portaos::DspStatus &dsp) noexcept {
    char  text[48] = "A ";
    char *out = number(text + 2, dsp.audio_metrics[0]);

    *out++ = ' ';
    *out++ = 'U';
    *out++ = ' ';
    number(out, dsp.audio_metrics[2]);
    return label.set_text(text);
}

bool registers(lacon::Label &label, const uint32_t *values) noexcept {
    char text[] = "C 00000000\nP 00000000\nL 00000000\nX 00000000";

    for (unsigned field = 0; field < 4; ++field)
        for (unsigned digit = 0; digit < 8; ++digit)
            text[field * 11 + 2 + digit] = "0123456789abcdef"[(values[field] >> (28 - digit * 4)) & 15];

    return label.set_text(text);
}

struct View {
    const portaos::app::Context *context;
    lacon::Slider               *slider;
    lacon::Label                *volume_label;
    Action                       action = Action::None;
    bool                         done = false, failed = false, audio_ready = false;

    void exit(lacon::Event &) noexcept {
        done = true;
    }

    void replay(lacon::Event &) noexcept {
        action = Action::Test;
    }

    void receive(lacon::Event &) noexcept {
        action = Action::Receive;
    }

    void stop(lacon::Event &) noexcept {
        action = Action::Stop;
    }

    void volume(lacon::Event &) noexcept {
        char           text[] = "Volume: 00";
        const unsigned value = slider->value();

        text[8] += value == 10;
        text[9] += value == 10 ? 0 : value;
        failed = !volume_label->set_text(text) || (audio_ready && !context->audio_volume(value));
    }
};

}

extern "C" int32_t app_entry(const portaos::app::Context *context) {
    if (!context || context->abi != portaos::app::Abi || context->size != sizeof(*context) ||
        !context->gui || !context->dsp_status || !context->dsp_start || !context->dsp_stop ||
        !context->rf_prepare || !context->audio_prepare || !context->audio_volume)
        return -1;

    const auto            &gui = *context->gui;
    const auto            &styles = *gui.styles;
    View                   view { context, nullptr, nullptr };
    portaos::app::GuiScope cleanup(gui);
    auto                  *title = new (std::nothrow) lacon::Label(gui.root);
    auto                  *codec_label = new (std::nothrow) lacon::Label(gui.root);
    auto                  *status = new (std::nothrow) lacon::Label(gui.root);
    auto                  *frequency_label = new (std::nothrow) lacon::Label(gui.root);
    auto                  *frequency = new (std::nothrow) lacon::Spinbox(gui.root);
    auto                  *volume_label = new (std::nothrow) lacon::Label(gui.root);
    auto                  *slider = new (std::nothrow) lacon::Slider(gui.root);
    auto                  *play = new (std::nothrow) lacon::Button(gui.root);
    auto                  *receive = new (std::nothrow) lacon::Button(gui.root);
    auto                  *stop = new (std::nothrow) lacon::Button(gui.root);
    auto                  *exit = new (std::nothrow) lacon::Button(gui.root);

    if (!title || !codec_label || !status || !frequency_label || !frequency || !volume_label || !slider || !play || !receive || !stop || !exit)
        return -2;

    view.slider = slider;
    view.volume_label = volume_label;
    slider->set_range(0, 10);
    slider->set_value(7);

    if (!title->set_position(8, 8) || !title->set_size(224, 24) || !title->set_text("DMR Voice") || !title->add_style(*styles.title) ||
        !codec_label->set_position(8, 34) || !codec_label->set_size(224, 20) || !codec_label->set_text("Audio init...") || !codec_label->add_style(*styles.small) ||
        !status->set_position(8, 58) || !status->set_size(224, 68) || !status->set_text("Ready: press RX") || !status->add_style(*styles.small) ||
        !frequency_label->set_position(8, 130) || !frequency_label->set_size(224, 20) || !frequency_label->set_text("RX MHz (apply: RX)") || !frequency_label->add_style(*styles.small) ||
        !frequency->set_digit_format(10, 4) || !frequency->set_range(100000000, 1000000000) || !frequency->set_value(433500000) || !frequency->set_step(10000) ||
        !frequency->set_position(8, 150) || !frequency->set_size(224, 32) || !frequency->add_style(*styles.row) ||
        !frequency->add_style(*styles.focus, { lacon::Part::Main, lacon::State::Focused }) ||
        !volume_label->set_position(8, 186) || !volume_label->set_size(224, 20) || !volume_label->set_text("Volume: 07") ||
        !slider->set_position(12, 210) || !slider->set_size(216, 22) || !slider->add_style(*styles.row) ||
        !slider->add_style(*styles.focus, { lacon::Part::Main, lacon::State::Focused }) ||
        !slider->add_style(*styles.pressed, { lacon::Part::Indicator, lacon::State::Default }) ||
        !slider->add_style(*styles.button, { lacon::Part::Knob, lacon::State::Default }))
        return -2;

    lacon::Button *buttons[] = { play, receive, stop, exit };
    const char    *captions[] = { "Test", "RX", "Stop", "Exit" };

    for (unsigned i = 0; i < 4; ++i) {
        auto          *button = buttons[i];
        auto          *caption = new (std::nothrow) lacon::Label(button);
        const unsigned width = i == 3 ? 224 : 70;

        if (!caption || !button->set_position(i == 3 ? 8 : 8 + i * 77, i == 3 ? 280 : 240) || !button->set_size(width, 30) ||
            !button->add_style(*styles.button) || !button->add_style(*styles.focus, { lacon::Part::Main, lacon::State::Focused }) ||
            !button->add_style(*styles.pressed, { lacon::Part::Main, lacon::State::Pressed }) ||
            !caption->set_position(4, 4) || !caption->set_size(width - 8, 22) || !caption->set_text(captions[i]))
            return -2;
    }

    if (!exit->add_event_handler<&View::exit>(lacon::EventCode::Clicked, &view) ||
        !play->add_event_handler<&View::replay>(lacon::EventCode::Clicked, &view) ||
        !receive->add_event_handler<&View::receive>(lacon::EventCode::Clicked, &view) ||
        !stop->add_event_handler<&View::stop>(lacon::EventCode::Clicked, &view) ||
        !slider->add_event_handler<&View::volume>(lacon::EventCode::ValueChanged, &view) ||
        !gui.group->add(*frequency) || !gui.group->add(*slider) || !gui.group->add(*play) || !gui.group->add(*receive) ||
        !gui.group->add(*stop) || !gui.group->add(*exit) || !gui.group->focus(*frequency))
        return -2;

    // First synchronous LCD flush completes before codec setup or M4 Start.
    if (!gui.pump(gui.cookie))
        return -4;

    if (view.done)
        return 42;

    const int32_t codec = context->audio_prepare();
    const bool    ready = codec > 0 && context->audio_volume(slider->value());

    view.audio_ready = ready;

    if (!codec_label->set_text(codec == 1 ? "WM8731 / 24 kHz" : codec == 2 ? "AK4951 / 24 kHz"
                                                                           : "Codec setup failed"))
        return -2;

    if (!ready && !diagnostic(*status, "Audio setup: ", codec > 0 ? -3 : codec))
        return -2;

    bool     started = false, live = false;
    uint32_t active_frequency = 0, shown_blocks = 0, shown_lost = 0;

    for (;;) {
        portaos::DspStatus observed {};

        if (started && !context->dsp_status(&observed))
            return -3;

        if (started && observed.result == portaos::DspFatal) {
            context->audio_volume(0);
            view.audio_ready = false;

            if (!codec_label->set_text("M4 fatal: reset required") || !registers(*status, observed.audio))
                return -2;

            // M4 has not parked. Keep app RAM alive and show the snapshot;
            // Stop/Exit cannot safely unload a faulted DMA/IRQ owner.
            for (;;) {
                if (!gui.pump(gui.cookie))
                    return -4;
            }
        }

        if (view.done)
            break;

        if (view.failed)
            return -5;

        if (ready && view.action != Action::None) {
            const Action action = view.action;

            view.action = Action::None;

            // Stop/park removes DMA/IRQ users before RF changes or pipeline reuse.
            if (!context->audio_volume(0) || !context->dsp_stop())
                return -5;

            if (!codec_label->set_text(codec == 1 ? "WM8731 / 24 kHz" : "AK4951 / 24 kHz"))
                return -2;

            started = false;
            view.audio_ready = ready;
            live = action == Action::Receive;
            shown_blocks = shown_lost = 0;

            if (action == Action::Stop) {
                if (!status->set_text("Stopped"))
                    return -2;
            } else {
                active_frequency = frequency->value();

                if (!status->set_text(live ? "RF setup..." : "IQ test / speech: 3.56 s") || !gui.pump(gui.cookie))
                    return -4;

                // A new button press during that refresh supersedes this action.
                if (view.done || view.action != Action::None)
                    continue;

                const int32_t rf = live ? context->rf_prepare(active_frequency, 24, 32) : 0;

                if (rf < 0) {
                    if (!context->dsp_stop() || !diagnostic(*status, "RF prepare: ", rf))
                        return -5;
                } else if (!context->audio_volume(slider->value())) {
                    return -5;
                } else if (!context->dsp_start(context->dsp_cookie, live ? 1 : 0)) {
                    if (!context->audio_volume(0) || !context->dsp_stop() || !status->set_text("DSP/RF start failed"))
                        return -5;
                } else {
                    started = true;
                    view.audio_ready = true;

                    if (live && (!codec_label->set_text("RX voice / audio DMA") || !counters(*status, active_frequency, {})))
                        return -2;
                }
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

                if (live) {
                    if (!diagnostic(*codec_label, "RX stopped: ", dsp.result) || !audio_counters(*volume_label, dsp) || !counters(*status, active_frequency, dsp))
                        return -2;
                } else if (live || dsp.result || dsp.frames != 178 || dsp.checksum != 0x808b18a7) {
                    if (!diagnostic(*status, live ? "RX stopped: " : "Self-test failed: ", dsp.result))
                        return -2;
                } else if (!status->set_text("IQ + speech PCM OK\nPlayback complete")) {
                    return -2;
                }
            } else if (live && ((!shown_blocks && dsp.frames) || dsp.frames - shown_blocks >= 120 || dsp.checksum != shown_lost)) {
                shown_blocks = dsp.frames;
                shown_lost = dsp.checksum;

                if (!audio_counters(*codec_label, dsp) || !counters(*status, active_frequency, dsp))
                    return -2;
            }
        }

        if (!gui.pump(gui.cookie))
            return -4;
    }

    // Launcher also stops/parks on every early return before reclaiming app RAM.
    return ready ? 42 : -5;
}
