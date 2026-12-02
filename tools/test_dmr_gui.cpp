#include "system/app_gui.hpp"
#include "system/theme.hpp"
#include "fonts/fonts.hpp"
#include "widgets/label.hpp"
#include "widgets/button.hpp"
#include "widgets/spinbox.hpp"
#include <cassert>
#include <cstring>

extern "C" int32_t app_entry(const portaos::app::Context *);

namespace {

unsigned scenario, pumps, starts, prepares, flushes;
bool     running, prepared, muted;

class Output : public lacon::DisplayOutput {
  public:
    bool flush(const lacon::Area &, const lacon::DrawBuffer &, lacon::Point) noexcept override {
        ++flushes;
        return true;
    }
};

lacon::Object *child_at(lacon::Object &root, unsigned index) {
    auto *child = root.first_child();

    while (index-- && child)
        child = child->next_sibling();

    assert(child);
    return child;
}

const char *label(lacon::Object &root, unsigned index) {
    return static_cast<lacon::Label *>(child_at(root, index))->text();
}

void click(lacon::Object &root, const char *text) {
    for (unsigned index = 7; index < 10; ++index) {
        auto *button = static_cast<lacon::Button *>(child_at(root, index));
        auto *caption = static_cast<lacon::Label *>(button->first_child());

        assert(std::strcmp(caption->text(), "Test") != 0);

        if (std::strcmp(caption->text(), text) == 0) {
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
    assert(pumps <= 8);

    if (pumps == 1) {
        assert(!starts && !prepares);
        assert(std::strcmp(label(root, 2), "Ready: press RX") == 0);
        assert(static_cast<lacon::Spinbox *>(child_at(root, 4))->set_value(446006250));

        if (scenario)
            click(root, "RX");
    }

    if (pumps == 2 && (scenario == 0 || scenario == 6))
        click(root, "Exit");

    if (scenario == 7 && pumps >= 3) {
        if (pumps == 3)
            return gui.refresh();

        assert(std::strcmp(label(root, 1), "M4 fatal: reset required") == 0);
        assert(running && prepared && muted);
        click(root, "Exit"); // Must not unload a faulted owner.
        return false;
    }

    if (scenario == 8 && pumps >= 3) {
        const char *expected = pumps <= 4 ? "CC 7\nLC IDs: 123 > 456" : pumps == 5 ? "CC 7\nLC IDs: 321 > 456"
                                                                    : pumps <= 7   ? "CC 7\nLC IDs: ?"
                                                                                   : "CC 8\nLC IDs: ?";

        assert(std::strcmp(label(root, 2), expected) == 0);
        assert(std::strcmp(label(root, 1), "RX voice / audio DMA") == 0);
        assert(std::strcmp(label(root, 5), "Volume: 07") == 0);

        const unsigned before = flushes;
        const bool     ok = gui.refresh();

        assert(ok);

        if (pumps == 4 || pumps == 7)
            assert(flushes == before); // Counters/hidden IDs/phase must not redraw.
        else
            assert(flushes > before); // Visible CC, IDs or validity changed.

        if (pumps == 8)
            click(root, "Exit");

        return ok;
    }

    if (pumps == 3) {
        if (scenario == 2 || scenario == 3) {
            assert(std::strcmp(label(root, 1), scenario == 2 ? "RX stopped: -43" : "RX stopped: -53") == 0);
            assert(std::strcmp(label(root, 5), "Volume: 07") == 0);
        } else if (scenario == 4)
            assert(std::strcmp(label(root, 2), "RF prepare: -6") == 0);
        else if (scenario == 5)
            assert(std::strcmp(label(root, 2), "DSP/RF start failed") == 0);
        else {
            assert(std::strcmp(label(root, 1), "RX voice / audio DMA") == 0);
            assert(std::strcmp(label(root, 5), "Volume: 07") == 0);
            assert(std::strcmp(label(root, 2), "CC 7\nLC IDs: 123 > 456") == 0);
        }

        click(root, scenario == 1 ? "Stop" : "Exit");
    }

    if (pumps == 4) {
        assert(!running && !prepared && muted);
        assert(std::strcmp(label(root, 2), "Stopped") == 0);
        click(root, "RX");
    }

    if (pumps == 6) {
        assert(starts == 2 && running);
        click(root, "Stop");
    }

    if (pumps == 7) {
        assert(!running && !prepared && muted);
        click(root, "Exit");
    }

    return gui.refresh();
}

bool start(void *, uint32_t mode) {
    assert(pumps >= 2 && !running && prepared && !muted && mode == 1);
    ++starts;

    if (scenario == 5)
        return false;

    running = true;
    return true;
}

bool stop() {
    assert(muted);
    running = prepared = false;
    return true;
}

int32_t rf_prepare(uint32_t frequency, uint32_t lna, uint32_t vga) {
    assert(!running && !prepared && muted);
    assert(frequency == 446006250 && lna == 24 && vga == 32);
    ++prepares;
    prepared = true;
    return scenario == 4 ? -6 : 0;
}

int32_t audio_prepare() {
    assert(pumps == 1);
    return scenario == 6 ? -1 : 2;
}

bool audio_volume(uint32_t level) {
    assert(level <= 10);
    muted = level == 0;
    return true;
}

bool status(portaos::DspStatus *value) {
    assert(starts);
    *value = {};
    value->running = 1;
    value->frames = 120;
    value->signalling = { 3, 1, 2, 1, 123, 456, 7, 5 };
    value->audio_metrics[0] = 75;
    value->audio_metrics[2] = 1;
    value->rx_metrics[0] = 875;
    value->rx_metrics[1] = 77;
    value->rx_metrics[2] = 8;
    value->rx_metrics[3] = 2;

    if (scenario == 8) {
        value->frames = pumps * 1200;
        value->checksum = pumps;
        value->signalling.bursts = pumps;
        value->signalling.flags = 4 | (pumps & 3);
        value->audio_metrics[0] = pumps * 750;
        value->audio_metrics[2] = pumps;
        value->rx_metrics[0] = pumps * 100;

        if (pumps >= 4)
            value->signalling.source = 321;

        if (pumps >= 5) {
            value->signalling.flags &= ~4u;
            value->signalling.source = pumps;
        }

        if (pumps >= 7)
            value->signalling.color_code = 8;
    }

    if (scenario == 2 || scenario == 3) {
        value->running = 0;
        value->result = scenario == 2 ? -43 : -53;
    }

    if (scenario == 7)
        value->result = portaos::DspFatal;

    running = value->running;
    return true;
}

}

int main() {
    lacon::Font normal(portaos::jetbrains_16), small(portaos::jetbrains_12);

    assert(portaos::theme::init(normal, small));

    for (scenario = 0; scenario < 9; ++scenario) {
        lacon::Object     root;
        lacon::DrawBuffer buffer;
        uint8_t           pixels[240 * 8 * 2];
        Output            output;

        pumps = starts = prepares = flushes = 0;
        running = prepared = muted = false;
        assert(root.set_size(240, 320) && root.add_style(portaos::theme::screen));
        assert(buffer.attach(pixels, sizeof(pixels), 240, 8, lacon::ColorFormat::RGB565));

        lacon::Display              display(root, buffer, output, { 240, 320 });
        portaos::AppGui             gui(root, display, pump);
        const portaos::app::Context context { portaos::app::Abi, sizeof(portaos::app::Context), 0, 0, &gui.api(), nullptr, status, start, nullptr, audio_prepare, audio_volume, rf_prepare, stop };
        const int                   expected = scenario == 6 ? -5 : scenario == 7 ? -4
                                                                                  : 42;

        assert(app_entry(&context) == expected);
        assert(running == (scenario == 7 || scenario == 8));
        assert(prepared == (scenario == 7 || scenario == 8));

        if (scenario == 0 || scenario == 6)
            assert(!starts && !prepares);
    }
}
