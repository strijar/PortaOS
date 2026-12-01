#include "system/app_gui.hpp"
#include "system/theme.hpp"
#include "fonts/fonts.hpp"
#include <cassert>
#include <cstring>
#include "widgets/label.hpp"
#include "core/group.hpp"
#include "widgets/slider.hpp"

extern "C" int32_t app_entry(const portaos::app::Context *);

namespace {

unsigned flushes, pumps, starts;
unsigned mode;
bool     fail_first;

class Output : public lacon::DisplayOutput {
  public:
    bool flush(const lacon::Area &, const lacon::DrawBuffer &, lacon::Point) noexcept override {
        if (pumps == 1)
            assert(!starts);
        ++flushes;
        return !fail_first;
    }
};

bool pump(void *cookie) {
    auto &gui = *static_cast<portaos::AppGui *>(cookie);

    ++pumps;

    if (pumps == 3 && mode == 0) {
        auto *slider = static_cast<lacon::Slider *>(gui.api().group->focused());

        slider->set_value(0);
        assert(slider->send_event(lacon::EventCode::ValueChanged));
        assert(gui.api().group->focus_next());
        assert(gui.api().group->focused()->send_event(lacon::EventCode::Clicked));
    }

    if ((mode == 0 && pumps == 5) || (mode == 2 && pumps == 2) || (mode == 7 && pumps == 1) || (mode >= 3 && pumps == 3)) {
        if (mode != 0)
            assert(gui.api().group->focus_next());

        assert(gui.api().group->focus_next());
        assert(gui.api().group->focused()->send_event(lacon::EventCode::Clicked));
    }

    if (mode == 3 && pumps == 3) {
        auto       *label = static_cast<lacon::Label *>(gui.api().root->first_child()->next_sibling()->next_sibling());
        lacon::Size size;

        assert(std::strcmp(label->text(), "Audio DMA error\nS 10080080\nC 86449000\nF 00000895\nI 00000004") == 0);
        assert(label->text_size(size) && size.height <= 80);
    }

    if ((mode == 4 || mode == 5) && pumps == 3) {
        auto *label = static_cast<lacon::Label *>(gui.api().root->first_child()->next_sibling()->next_sibling());

        assert(std::strcmp(label->text(), mode == 4 ? "Audio underrun" : "Audio producer error") == 0);
    }

    if ((mode == 0 || mode >= 8) && pumps == 3) {
        auto *label = static_cast<lacon::Label *>(gui.api().root->first_child()->next_sibling()->next_sibling());

        assert(std::strcmp(label->text(), mode == 8 ? "IQ PCM test failed" : mode == 9 ? "Audio flush test failed"
                                                                         : mode == 10  ? "Audio service error"
                                                                                       : "IQ + speech PCM OK\nPlayback complete\nReplay to hear again") == 0);
    }

    assert(pumps <= 5);
    return gui.refresh();
}

bool start(void *) {
    assert(pumps >= 1 && flushes && !fail_first && mode != 2);
    ++starts;
    return true;
}

int32_t audio_prepare() {
    assert(pumps == 1 && flushes && !fail_first);
    return mode == 2 ? -1 : 2;
}

bool audio_volume(uint32_t level) {
    return level <= 10;
}

bool status(portaos::DspStatus *value) {
    assert(starts >= 1);
    *value = {
        starts,
        mode == 6 ? 1u : 0u,
        mode == 6 ? 0u : 178u,
        0x808b18a7,
        mode == 3 ? -12 : mode == 4 ? -15
                      : mode == 5   ? -16
                      : mode == 8   ? -23
                      : mode == 9   ? -24
                      : mode == 10  ? -17
                                    : 0,
        {0x10080080, 0x86449000, 0x895, 4}
    };
    return true;
}

}

int main() {
    lacon::Font normal(portaos::jetbrains_16), small(portaos::jetbrains_12);

    assert(portaos::theme::init(normal, small));

    for (mode = 0; mode < 11; ++mode) {
        lacon::Object     root;
        lacon::DrawBuffer buffer;
        uint8_t           pixels[240 * 8 * 2];
        Output            output;

        fail_first = mode == 1;
        flushes = pumps = starts = 0;
        assert(root.set_size(240, 320) && root.add_style(portaos::theme::screen));
        assert(buffer.attach(pixels, sizeof(pixels), 240, 8, lacon::ColorFormat::RGB565));

        lacon::Display              display(root, buffer, output, { 240, 320 });
        portaos::AppGui             gui(root, display, pump);
        const portaos::app::Context context { portaos::app::Abi, sizeof(portaos::app::Context), 0, 0, &gui.api(), nullptr, status, start, nullptr, audio_prepare, audio_volume };

        const int expected[] = { 42, -4, -5, -5, -5, -5, 42, 42, -5, -5, -5 };

        assert(app_entry(&context) == expected[mode]);
        assert(starts == (mode == 0 ? 2u : ((mode >= 3 && mode <= 6) || mode >= 8) ? 1u
                                                                                   : 0u));
    }
}
