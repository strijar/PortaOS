#include "system/app_abi.hpp"
#include "widgets/label.hpp"
#include "widgets/button.hpp"
#include "widgets/slider.hpp"
#include "core/group.hpp"
#include <new>

namespace {

struct View {
    const portaos::app::Context *context;
    lacon::Slider               *slider;
    lacon::Label                *volume_label;
    bool                         done = false, play = true, failed = false;

    void exit(lacon::Event &) noexcept {
        done = true;
    }
    void replay(lacon::Event &) noexcept {
        play = true;
    }
    void volume(lacon::Event &) noexcept {
        char           text[] = "Volume: 00";
        const unsigned value = slider->value();

        text[8] += value == 10;
        text[9] += value == 10 ? 0 : value;
        failed = !volume_label->set_text(text) || !context->audio_volume(value);
    }
};

}

extern "C" int32_t app_entry(const portaos::app::Context *context) {
    if (!context || context->abi != portaos::app::Abi || context->size != sizeof(*context) ||
        !context->gui || !context->dsp_status || !context->dsp_start ||
        !context->audio_prepare || !context->audio_volume)
        return -1;

    const auto            &gui = *context->gui;
    const auto            &styles = *gui.styles;
    View                   view { context, nullptr, nullptr };
    portaos::app::GuiScope cleanup(gui);
    auto                  *title = new (std::nothrow) lacon::Label(gui.root);
    auto                  *codec_label = new (std::nothrow) lacon::Label(gui.root);
    auto                  *status = new (std::nothrow) lacon::Label(gui.root);
    auto                  *volume_label = new (std::nothrow) lacon::Label(gui.root);
    auto                  *slider = new (std::nothrow) lacon::Slider(gui.root);
    auto                  *play = new (std::nothrow) lacon::Button(gui.root);
    auto                  *exit = new (std::nothrow) lacon::Button(gui.root);

    if (!title || !codec_label || !status || !volume_label || !slider || !play || !exit)
        return -2;

    auto *play_caption = new (std::nothrow) lacon::Label(play);
    auto *exit_caption = new (std::nothrow) lacon::Label(exit);

    view.slider = slider;
    view.volume_label = volume_label;
    slider->set_range(0, 10);
    slider->set_value(7);

    if (!play_caption || !exit_caption ||
        !title->set_position(8, 8) || !title->set_size(224, 24) || !title->set_text("DMR Voice") || !title->add_style(*styles.title) ||
        !codec_label->set_position(8, 40) || !codec_label->set_size(224, 22) || !codec_label->set_text("Audio init...") || !codec_label->add_style(*styles.small) ||
        !status->set_position(8, 72) || !status->set_size(224, 80) || !status->set_text("IQ test + speech 3.56 s\nNo RF yet") || !status->add_style(*styles.small) ||
        !volume_label->set_position(8, 158) || !volume_label->set_size(224, 24) || !volume_label->set_text("Volume: 07") ||
        !slider->set_position(12, 190) || !slider->set_size(216, 24) || !slider->add_style(*styles.row) ||
        !slider->add_style(*styles.focus, { lacon::Part::Main, lacon::State::Focused }) ||
        !slider->add_style(*styles.pressed, { lacon::Part::Indicator, lacon::State::Default }) ||
        !slider->add_style(*styles.button, { lacon::Part::Knob, lacon::State::Default }) ||
        !play->set_position(16, 260) || !play->set_size(96, 30) || !play->add_style(*styles.button) ||
        !play->add_style(*styles.focus, { lacon::Part::Main, lacon::State::Focused }) ||
        !play->add_style(*styles.pressed, { lacon::Part::Main, lacon::State::Pressed }) ||
        !play_caption->set_position(4, 4) || !play_caption->set_size(88, 22) || !play_caption->set_text("Replay") ||
        !exit->set_position(128, 260) || !exit->set_size(96, 30) || !exit->add_style(*styles.button) ||
        !exit->add_style(*styles.focus, { lacon::Part::Main, lacon::State::Focused }) ||
        !exit->add_style(*styles.pressed, { lacon::Part::Main, lacon::State::Pressed }) ||
        !exit_caption->set_position(4, 4) || !exit_caption->set_size(88, 22) || !exit_caption->set_text("Exit"))
        return -2;

    if (!exit->add_event_handler<&View::exit>(lacon::EventCode::Clicked, &view) ||
        !play->add_event_handler<&View::replay>(lacon::EventCode::Clicked, &view) ||
        !slider->add_event_handler<&View::volume>(lacon::EventCode::ValueChanged, &view) ||
        !gui.group->add(*slider) || !gui.group->add(*play) || !gui.group->add(*exit) || !gui.group->focus(*slider))
        return -2;

    // First synchronous LCD flush completes before codec setup or M4 Start.
    if (!gui.pump(gui.cookie))
        return -4;

    if (view.done)
        return 42;

    const int32_t codec = context->audio_prepare();
    const bool    ready = codec > 0 && context->audio_volume(7);

    if (!codec_label->set_text(codec == 1 ? "WM8731 / 24 kHz" : codec == 2 ? "AK4951 / 24 kHz"
                                                            : codec == -1  ? "Codec not detected"
                                                            : codec == -2  ? "Audio PLL failed"
                                                                           : "Codec setup failed"))
        return -2;

    if (codec > 0 && !ready && !status->set_text("Codec volume error"))
        return -2;

    bool started = false, reported = false, passed = false;

    while (!view.done) {
        portaos::DspStatus dsp {};

        if (started && !context->dsp_status(&dsp))
            return -3;

        if (view.failed) {
            if (!status->set_text("Volume I2C error"))
                return -2;
        } else if (ready && view.play && (!started || !dsp.running)) {
            if (!context->dsp_start(context->dsp_cookie))
                return -6;

            started = true;
            reported = passed = view.play = false;

            if (!status->set_text("IQ test / speech: 3.56 s"))
                return -2;
        } else if (started && !reported && !dsp.running) {
            passed = dsp.frames == 178 && dsp.checksum == 0x808b18a7 && dsp.result == 0;
            reported = true;

            char diagnostic[] = "Audio DMA error\nS 00000000\nC 00000000\nF 00000000\nI 00000000";

            for (unsigned field = 0; field < 4; ++field)
                for (unsigned digit = 0; digit < 8; ++digit)
                    diagnostic[18 + field * 11 + digit] = "0123456789abcdef"[(dsp.audio[field] >> (28 - digit * 4)) & 15];

            if (!status->set_text(passed ? "IQ + speech PCM OK\nPlayback complete\nReplay to hear again" : dsp.result == -11 ? "Audio not ready"
                                                                                                       : dsp.result == -12   ? diagnostic
                                                                                                       : dsp.result == -13   ? "Audio DMA timeout"
                                                                                                       : dsp.result == -15   ? "Audio underrun"
                                                                                                       : dsp.result == -16   ? "Audio producer error"
                                                                                                       : dsp.result == -17   ? "Audio service error"
                                                                                                       : dsp.result == -21   ? "PHY storage error"
                                                                                                       : dsp.result == -22   ? "Frontend test failed"
                                                                                                       : dsp.result == -23   ? "IQ PCM test failed"
                                                                                                       : dsp.result == -24   ? "Audio flush test failed"
                                                                                                                             : "M4 audio/decode error"))
                return -2;
        }

        if (!gui.pump(gui.cookie))
            return -4;
    }

    // User cancellation is a normal exit, not a failed PCM self-test.
    // The launcher still waits for M4 park and checks its final DSP result.
    return ready && !view.failed && (!reported || passed) ? 42 : -5;
}
