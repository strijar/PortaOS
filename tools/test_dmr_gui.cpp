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

unsigned     scenario, pumps, starts, prepares, flushes, stops, retunes, lower_flushes;
bool         running, prepared, muted;
lacon::Point knob_probe;
uint16_t     knob_pixel;

// Observed signal and the five visible rows after each GUI iteration.
struct HistoryEvent {
    uint32_t    source;
    int32_t     cc;
    bool        active, valid, unchanged;
    const char *rows[5];
};

const HistoryEvent history_events[] = {
    {123,  7,  true,  true,  false, { "CC:7 123 -> 456", "", "", "", "" }                                                            },
    { 123, 7,  true,  true,  true,  { "CC:7 123 -> 456", "", "", "", "" }                                                            },
    { 0,   -1, true,  false, true,  { "CC:7 123 -> 456", "", "", "", "" }                                                            },
    { 123, 7,  false, false, true,  { "CC:7 123 -> 456", "", "", "", "" }                                                            },
    { 123, 7,  true,  true,  true,  { "CC:7 123 -> 456", "", "", "", "" }                                                            },
    { 123, 7,  false, false, true,  { "CC:7 123 -> 456", "", "", "", "" }                                                            },
    { 0,   -1, true,  false, true,  { "CC:7 123 -> 456", "", "", "", "" }                                                            },
    { 321, 7,  true,  true,  false, { "CC:7 321 -> 456", "", "", "", "" }                                                            },
    { 322, 7,  true,  true,  true,  { "CC:7 321 -> 456", "", "", "", "" }                                                            },
    { 0,   -1, false, false, false, { "CC:7 322 -> 456", "CC:7 123 -> 456", "", "", "" }                                             },
    { 322, 8,  true,  true,  false, { "CC:8 322 -> 456", "CC:7 123 -> 456", "", "", "" }                                             },
    { 0,   -1, false, false, false, { "CC:8 322 -> 456", "CC:7 322 -> 456", "CC:7 123 -> 456", "", "" }                              },
    { 400, 8,  true,  true,  false, { "CC:8 400 -> 456", "CC:7 322 -> 456", "CC:7 123 -> 456", "", "" }                              },
    { 0,   -1, false, false, false, { "CC:8 400 -> 456", "CC:8 322 -> 456", "CC:7 322 -> 456", "CC:7 123 -> 456", "" }               },
    { 500, 8,  true,  true,  false, { "CC:8 500 -> 456", "CC:8 322 -> 456", "CC:7 322 -> 456", "CC:7 123 -> 456", "" }               },
    { 0,   -1, false, false, false, { "CC:8 500 -> 456", "CC:8 400 -> 456", "CC:8 322 -> 456", "CC:7 322 -> 456", "CC:7 123 -> 456" }},
    { 600, 8,  true,  true,  false, { "CC:8 600 -> 456", "CC:8 400 -> 456", "CC:8 322 -> 456", "CC:7 322 -> 456", "CC:7 123 -> 456" }},
    { 0,   -1, false, false, false, { "CC:8 600 -> 456", "CC:8 500 -> 456", "CC:8 400 -> 456", "CC:8 322 -> 456", "CC:7 322 -> 456" }},
    { 0,   -1, true,  false, true,  { "CC:8 600 -> 456", "CC:8 500 -> 456", "CC:8 400 -> 456", "CC:8 322 -> 456", "CC:7 322 -> 456" }},
    { 0,   -1, false, false, true,  { "CC:8 600 -> 456", "CC:8 500 -> 456", "CC:8 400 -> 456", "CC:8 322 -> 456", "CC:7 322 -> 456" }},
};

class Output : public lacon::DisplayOutput {
  public:
    bool flush(const lacon::Area &area, const lacon::DrawBuffer &buffer, lacon::Point origin) noexcept override {
        if (knob_probe.x >= area.x1 && knob_probe.x <= area.x2 && knob_probe.y >= area.y1 && knob_probe.y <= area.y2)
            std::memcpy(&knob_pixel, buffer.pixel(knob_probe.x - origin.x, knob_probe.y - origin.y), sizeof(knob_pixel));

        if (area.y2 >= 86 && area.y1 < 158)
            ++lower_flushes;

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
    auto *button = static_cast<lacon::Button *>(child_at(root, 5));
    auto *caption = static_cast<lacon::Label *>(button->first_child());

    assert(child_at(root, 9)->next_sibling() == nullptr);
    assert(std::strcmp(caption->text(), "Exit") == 0);
    assert(std::strcmp(text, "Exit") == 0);
    assert(button->send_event(lacon::EventCode::Clicked));
}

bool pump(void *cookie) {
    auto &gui = *static_cast<portaos::AppGui *>(cookie);
    auto &root = *gui.api().root;

    ++pumps;
    assert(pumps <= 32);

    if (pumps == 1) {
        assert(!starts && !prepares);
        assert(std::strcmp(label(root, 1), "RX MHz:") == 0);

        auto       *frequency = child_at(root, 2);
        const auto *font = static_cast<const lacon::Font *>(frequency->style_value(lacon::StyleProperty::TextFont).pointer);

        assert(font && frequency->height() == font->line_height());
        knob_probe = { 88 + 144 * 7 / 10 - 1, 8 + font->line_height() + 12 + font->line_height() / 2 };
        assert(gui.refresh());
        assert(knob_pixel == lacon::Color::hex(0xffd18b).to_rgb565());
        assert(gui.api().group->focus(*child_at(root, 4)) && gui.refresh());
        assert(knob_pixel == lacon::Color::hex(0x141f36).to_rgb565());
        assert(gui.api().group->focus(*frequency) && gui.refresh());
        assert(knob_pixel == lacon::Color::hex(0xffd18b).to_rgb565());
        assert(std::strcmp(label(root, 0), "Starting RX...") == 0);
        assert(static_cast<lacon::Spinbox *>(child_at(root, 2))->set_value(446006250));

        if (!scenario)
            click(root, "Exit");
    }

    if (pumps == 2 && (scenario == 0 || scenario == 6))
        click(root, "Exit");

    if (scenario == 7 && pumps >= 3) {
        if (pumps == 3)
            return gui.refresh();

        assert(std::strncmp(label(root, 0), "M4 fatal: reset required\n", 24) == 0);
        assert(running && prepared && muted);
        click(root, "Exit"); // Must not unload a faulted owner.
        return false;
    }

    if (scenario == 12 && pumps >= 3) {
        if (pumps == 3)
            assert(static_cast<lacon::Spinbox *>(child_at(root, 2))->set_value(446200000));

        if (pumps == 4)
            assert(starts == 1 && stops == 1 && !retunes);

        if (pumps == 5) {
            assert(starts == 1 && stops == 1 && retunes == 1 && running && !muted);
            click(root, "Exit");
        }

        return gui.refresh();
    }

    if (scenario >= 9 && pumps >= 3) {
        auto *frequency = static_cast<lacon::Spinbox *>(child_at(root, 2));

        if (pumps == 3) {
            assert(starts == 1 && stops == 1 && !retunes);
            assert(frequency->set_value(446100000));
            assert(frequency->set_value(446200000)); // Coalesce before applying RF.
        }

        if (pumps == 4) {
            assert(starts == 1 && retunes == 1 && prepares == 1);

            if (scenario != 9) {
                assert(!running && muted && stops == 2);
                assert(std::strcmp(label(root, 0), scenario == 10 ? "RX tune: -9" : "RX tune: -11") == 0);
                click(root, "Exit");
            } else {
                assert(running && !muted && stops == 1);
                assert(std::strcmp(label(root, 0), "CC:7 123 -> 456") == 0);
                assert(frequency->set_value(446200000));
            }
        }

        if (pumps == 5) {
            assert(retunes == 1 && starts == 1 && stops == 1);
            click(root, "Exit");
        }

        return gui.refresh();
    }

    if (scenario == 8 && pumps >= 3) {
        const unsigned step = pumps - 3;
        const auto    &event = history_events[step];

        for (unsigned row = 0; row < 5; ++row)
            assert(std::strcmp(label(root, row ? 5 + row : 0), event.rows[row]) == 0);

        const unsigned before = flushes, lower_before = lower_flushes;
        const bool     ok = gui.refresh();

        assert(ok);

        if (event.active)
            assert(lower_flushes == lower_before); // Only the top row may redraw during speech.

        if (event.unchanged)
            assert(flushes == before);

        if (step + 1 == sizeof(history_events) / sizeof(history_events[0]))
            click(root, "Exit");

        return ok;
    }

    if (pumps == 3) {
        if (scenario == 2 || scenario == 3) {
            assert(std::strcmp(label(root, 0), scenario == 2 ? "RX stopped: -43" : "RX stopped: -53") == 0);
            assert(std::strcmp(label(root, 3), "Volume") == 0);
        } else if (scenario == 4)
            assert(std::strcmp(label(root, 0), "RF prepare: -6") == 0);
        else if (scenario == 5)
            assert(std::strcmp(label(root, 0), "DSP/RF start failed") == 0);
        else {
            assert(std::strcmp(label(root, 3), "Volume") == 0);
            assert(std::strcmp(label(root, 0), "CC:7 123 -> 456") == 0);
        }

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
    ++stops;
    running = prepared = false;
    return true;
}

int32_t rf_prepare(uint32_t frequency, uint32_t lna, uint32_t vga) {
    assert(!running && !prepared && muted);
    assert(frequency == 446006250u && lna == 24 && vga == 32);
    ++prepares;
    prepared = true;
    return scenario == 4 ? -6 : 0;
}

int32_t rf_retune(uint32_t frequency, uint32_t lna, uint32_t vga) {
    assert(running && prepared && muted && starts == 1 && stops == 1);
    assert(frequency == 446200000 && lna == 24 && vga == 32);
    ++retunes;
    return scenario == 10 ? -9 : scenario == 11 ? -11
                                                : 0;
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
    value->signalling = { 3, 1, 2, 1, 123, 456, 7, 5 | portaos::RxCallActive };
    value->audio_metrics[0] = 75;
    value->audio_metrics[2] = 1;
    value->rx_metrics[0] = 875;
    value->rx_metrics[1] = 77;
    value->rx_metrics[2] = 8;
    value->rx_metrics[3] = 2;

    if (scenario == 8) {
        const auto &event = history_events[pumps - 2];

        value->frames = pumps * 1200;
        value->signalling = { pumps, pumps, pumps, pumps, event.source, 456, event.cc, (event.active ? portaos::RxCallActive : 0u) | (event.valid ? 4u : 0u) | (pumps & 3) };
    }

    if (scenario == 2 || scenario == 3) {
        value->running = 0;
        value->result = scenario == 2 ? -43 : -53;
    }

    if (scenario == 12 && pumps < 4)
        value->frames = 0;

    if (retunes)
        value->signalling = {};

    if (scenario == 7)
        value->result = portaos::DspFatal;

    running = value->running;
    return true;
}

}

int main() {
    lacon::Font normal(portaos::jetbrains_16), small(portaos::jetbrains_12);

    assert(portaos::theme::init(normal, small));

    for (scenario = 0; scenario < 13; ++scenario) {
        lacon::Object     root;
        lacon::DrawBuffer buffer;
        uint8_t           pixels[240 * 8 * 2];
        Output            output;

        pumps = starts = prepares = flushes = stops = retunes = 0;
        running = prepared = muted = false;
        assert(root.set_size(240, 320) && root.add_style(portaos::theme::screen));
        assert(buffer.attach(pixels, sizeof(pixels), 240, 8, lacon::ColorFormat::RGB565));

        lacon::Display              display(root, buffer, output, { 240, 320 });
        portaos::AppGui             gui(root, display, pump);
        const portaos::app::Context context { portaos::app::Abi, sizeof(portaos::app::Context), 0, 0, &gui.api(), nullptr, status, start, nullptr, audio_prepare, audio_volume, rf_prepare, stop, rf_retune };
        const int                   expected = scenario == 6 ? -5 : scenario == 7 ? -4
                                                                                  : 0;

        assert(app_entry(&context) == expected);
        assert(running == (scenario == 1 || scenario == 7 || scenario == 8 || scenario == 9 || scenario == 12));
        assert(prepared == (scenario == 1 || scenario == 7 || scenario == 8 || scenario == 9 || scenario == 12));

        if (scenario == 0 || scenario == 6)
            assert(!starts && !prepares);
    }
}
