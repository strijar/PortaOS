#include "system/app_gui.hpp"
#include "system/theme.hpp"
#include "fonts/fonts.hpp"
#include "widgets/label.hpp"
#include "widgets/button.hpp"
#include "widgets/spinbox.hpp"
#include <cassert>
#include <cstring>
#include <vector>

extern "C" int32_t app_entry(const portaos::app::Context *);

namespace {

unsigned              scenario, pumps, flushes, prepares, starts, active_mode;
bool                  running, prepared, muted;
std::vector<unsigned> operations;

class Output : public lacon::DisplayOutput {
  public:
    bool flush(const lacon::Area &, const lacon::DrawBuffer &, lacon::Point) noexcept override {
        if (pumps == 1)
            assert(!starts && !prepares);

        ++flushes;
        return scenario != 1;
    }
};

lacon::Object *child_at(lacon::Object &root, unsigned index) {
    auto *child = root.first_child();

    while (index-- && child)
        child = child->next_sibling();

    assert(child);
    return child;
}

void click(lacon::Object &root, const char *text) {
    for (unsigned index = 7; index < 11; ++index) {
        auto *button = static_cast<lacon::Button *>(child_at(root, index));
        auto *label = static_cast<lacon::Label *>(button->first_child());

        if (std::strcmp(label->text(), text) == 0) {
            assert(button->send_event(lacon::EventCode::Clicked));
            return;
        }
    }

    assert(false);
}

bool pump(void *cookie) {
    auto &gui = *static_cast<portaos::AppGui *>(cookie);
    auto &root = *gui.api().root;

    ++pumps;
    assert(pumps <= 10);

    if (scenario == 13) {
        assert(!starts && !prepares);

        auto *status = static_cast<lacon::Label *>(child_at(root, 2));

        assert(std::strcmp(status->text(), "Ready: press RX") == 0);

        if (pumps == 3)
            click(root, "Exit");

        return gui.refresh();
    }

    if (pumps == 1)
        click(root, scenario == 3 ? "Exit" : "Test");

    if (scenario == 2 && pumps == 2)
        click(root, "Exit");

    if (scenario == 7 && pumps >= 3) {
        if (pumps == 3) {
            click(root, "Stop");
        } else {
            auto *label = static_cast<lacon::Label *>(child_at(root, 2));
            auto *codec = static_cast<lacon::Label *>(child_at(root, 1));

            assert(std::strcmp(label->text(), "C 00008200\nP 10001234\nL 14000101\nX 000e0003") == 0);
            assert(std::strcmp(codec->text(), "M4 fatal: reset required") == 0);
            assert(operations == (std::vector<unsigned> { 1, 10 }));
            assert(muted && running);
            click(root, "Exit");
        }

        return pumps < 5 && gui.refresh();
    }

    if (pumps == 3) {
        auto *status = static_cast<lacon::Label *>(root.first_child()->next_sibling()->next_sibling());

        assert(std::strcmp(status->text(), scenario == 6 ? "Self-test failed: -15" : "IQ + speech PCM OK\nPlayback complete") == 0);

        auto *frequency = static_cast<lacon::Spinbox *>(child_at(root, 4));

        assert(frequency->set_value(446006250));

        click(root, scenario == 6 ? "Exit" : "RX");
    }

    if (pumps == 5) {
        auto       *status = static_cast<lacon::Label *>(root.first_child()->next_sibling()->next_sibling());
        const char *expected = scenario == 12 ? "IQ 17 L 2\nSync V 1 D 2\nB 3 P 1 CC 7\n123 > 456" : scenario == 10 ? "IQ 1 L 0\nSync V 1 D 2\nB 3 P 1 CC 7\n123 > 456"
                                                                                                 : scenario == 11   ? "IQ 0 L 3\nSync V 0 D 0\nB 0 P 0 CC ?\nLC IDs: ?"
                                                                                                 : scenario == 4    ? "RF prepare: -6"
                                                                                                 : scenario == 5    ? "DSP/RF start failed"
                                                                                                                    : "IQ 120 L 2\nSync V 1 D 2\nB 3 P 1 CC 7\n123 > 456";
        lacon::Size size;

        if (scenario == 8 || scenario == 9) {
            auto *codec = static_cast<lacon::Label *>(child_at(root, 1));

            assert(std::strcmp(codec->text(), scenario == 9 ? "RX stopped: -53" : "RX stopped: -43") == 0);
        }

        if (scenario == 12) {
            auto *codec = static_cast<lacon::Label *>(child_at(root, 1));

            assert(std::strcmp(codec->text(), "RX stopped: -55") == 0);
        }

        if (scenario == 0 || scenario == 10 || scenario == 11) {
            auto *codec = static_cast<lacon::Label *>(child_at(root, 1));

            assert(std::strcmp(codec->text(), "A 75 U 0") == 0);
        }

        assert(std::strcmp(status->text(), expected) == 0);
        assert(status->text_size(size) && size.height <= 68);
        click(root, (scenario >= 4 && scenario < 10) || scenario == 12 ? "Exit" : "Stop");
    }

    if (pumps == 6) {
        assert(!running && !prepared && muted);
        click(root, scenario >= 10 ? "Exit" : "RX");
    }

    if (pumps == 8)
        click(root, "Test");

    if (pumps == 10)
        click(root, "Exit");

    return gui.refresh();
}

bool start(void *, uint32_t mode) {
    assert(pumps >= 2 && flushes && !running);
    assert(!muted);
    assert(mode <= 1 && prepared == (mode == 1));
    operations.push_back(10 + mode);
    ++starts;
    active_mode = mode;

    if (scenario == 5 && mode == 1)
        return false;

    running = true;
    return true;
}

bool stop() {
    assert(muted);
    operations.push_back(1);
    running = prepared = false;
    return true;
}

int32_t rf_prepare(uint32_t frequency, uint32_t lna, uint32_t vga) {
    assert(!running && !prepared && muted);
    assert(frequency == 446006250 && lna == 24 && vga == 32);
    operations.push_back(2);
    ++prepares;
    prepared = true;
    return scenario == 4 ? -6 : 0;
}

int32_t audio_prepare() {
    assert(pumps == 1 && flushes);
    return scenario == 2 ? -1 : 2;
}

bool audio_volume(uint32_t level) {
    assert(level <= 10);
    muted = level == 0;
    return true;
}

bool status(portaos::DspStatus *value) {
    assert(starts);
    *value = {};

    if (scenario == 7) {
        value->running = 1;
        value->result = portaos::DspFatal;
        value->audio[0] = 0x8200;
        value->audio[1] = 0x10001234;
        value->audio[2] = 0x14000101;
        value->audio[3] = 0x000e0003;
        return true;
    }
    value->running = active_mode;
    value->frames = active_mode ? 120 : 178;
    value->checksum = active_mode ? 2 : 0x808b18a7;
    value->result = scenario == 6 ? -15 : 0;

    if (active_mode && scenario >= 10) {
        value->frames = scenario == 10 ? 1 : 0;
        value->checksum = scenario == 10 ? 0 : 3;
    }

    if (active_mode && scenario != 11)
        value->signalling = { 3, 1, 2, 1, 123, 456, 7, 5 };

    if (active_mode) {
        value->audio_metrics[0] = 75;
        value->audio_metrics[1] = 13;
        value->rx_metrics[0] = 900;
        value->rx_metrics[1] = 12;
        value->rx_metrics[2] = value->checksum;
        value->rx_metrics[3] = 0;
    }

    if ((scenario == 8 || scenario == 9) && active_mode) {
        value->running = 0;
        value->result = -43;
        value->audio[0] = 0x8a480400;
        value->audio[1] = 0x10080200;
        value->audio[2] = 0x2000e110;
        value->audio[3] = 0x61001;

        if (scenario == 9) {
            value->result = -53;
            value->audio[0] = 1;
            value->audio[1] = 1;
            value->audio[2] = 0x200;
            value->audio[3] = 0x1f03;
        }
    }

    if (scenario == 12 && active_mode) {
        // Finish before the first running RX snapshot reaches the GUI.
        value->running = 0;
        value->result = -55;
        value->audio[3] = 0xa5030102;
        value->frames = 17;
        value->checksum = 2;
        value->rx_metrics[0] = 700;
        value->rx_metrics[1] = 40;
        value->rx_metrics[2] = value->rx_metrics[3] = 1;
    }

    running = value->running;
    return true;
}

}

int main() {
    lacon::Font normal(portaos::jetbrains_16), small(portaos::jetbrains_12);

    assert(portaos::theme::init(normal, small));

    for (scenario = 0; scenario < 14; ++scenario) {
        lacon::Object     root;
        lacon::DrawBuffer buffer;
        uint8_t           pixels[240 * 8 * 2];
        Output            output;

        pumps = flushes = prepares = starts = 0;
        running = prepared = muted = false;
        operations.clear();
        assert(root.set_size(240, 320) && root.add_style(portaos::theme::screen));
        assert(buffer.attach(pixels, sizeof(pixels), 240, 8, lacon::ColorFormat::RGB565));

        lacon::Display              display(root, buffer, output, { 240, 320 });
        portaos::AppGui             gui(root, display, pump);
        const portaos::app::Context context { portaos::app::Abi, sizeof(portaos::app::Context), 0, 0, &gui.api(), nullptr, status, start, nullptr, audio_prepare, audio_volume, rf_prepare, stop };
        const int                   expected[] = { 42, -4, -5, 42, 42, 42, 42, -4, 42, 42, 42, 42, 42, 42 };

        assert(app_entry(&context) == expected[scenario]);
        assert(running == (scenario == 7) && !prepared);

        if (!scenario)
            assert(operations == (std::vector<unsigned> { 1, 10, 1, 1, 2, 11, 1, 1, 2, 11, 1, 10, 1 }));

        if (scenario >= 1 && scenario <= 3)
            assert(starts == 0 && prepares == 0);

        if (scenario == 4)
            assert(operations == (std::vector<unsigned> { 1, 10, 1, 1, 2, 1 }));

        if (scenario == 5)
            assert(operations == (std::vector<unsigned> { 1, 10, 1, 1, 2, 11, 1 }));
    }
}
