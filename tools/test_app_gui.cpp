#include "system/app_gui.hpp"
#include "system/theme.hpp"
#include "fonts/fonts.hpp"
#include "widgets/label.hpp"
#include "widgets/slider.hpp"
#include "widgets/button.hpp"
#include "widgets/image.hpp"
#include "widgets/dropdown.hpp"
#include "widgets/textarea.hpp"
#include "widgets/keyboard.hpp"
#include "widgets/table.hpp"
#include "widgets/spinbox.hpp"
#include "widgets/switch.hpp"
#include "widgets/spectrum.hpp"
#include "widgets/waterfall.hpp"
#include <array>
#include <cassert>
#include <cstring>

namespace {

class Output : public lacon::DisplayOutput {
  public:
    std::array<uint16_t, 240 * 320> pixels {};
    bool                            flush(const lacon::Area &area, const lacon::DrawBuffer &buffer, lacon::Point origin) noexcept override {
        for (int y = area.y1; y <= area.y2; ++y)
            std::memcpy(&pixels[y * 240 + area.x1], buffer.pixel(area.x1 - origin.x, y - origin.y), area.width() * 2);

        return true;
    }
};

}

struct State {
    unsigned changes = 0, clicks = 0, lost = 0;
    void     changed(lacon::Event &) noexcept {
        ++changes;
    }
    void clicked(lacon::Event &) noexcept {
        ++clicks;
    }
    void press_lost(lacon::Event &) noexcept {
        ++lost;
    }
};

int main() {
    using P = lacon::StyleProperty;
    lacon::Font       normal(portaos::jetbrains_16), small(portaos::jetbrains_12);
    lacon::Object     root;
    lacon::DrawBuffer buffer;
    uint8_t           pixels[240 * 8 * 2];
    Output            output;

    assert(portaos::theme::init(normal, small));
    assert(root.set_size(240, 320) && root.add_style(portaos::theme::screen));
    assert(buffer.attach(pixels, sizeof(pixels), 240, 8, lacon::ColorFormat::RGB565));

    lacon::Display display(root, buffer, output, { 240, 320 });

    for (unsigned iteration = 0; iteration < 100; ++iteration) {
        portaos::AppGui session(root, display, nullptr);
        State           state;

        {
            portaos::app::GuiScope cleanup(session.api());
            const auto            &gui = session.api();
            auto                  *label = new lacon::Label(gui.root);
            auto                  *slider = new lacon::Slider(gui.root);
            auto                  *button = new lacon::Button(gui.root);
            auto                  *dropdown = new lacon::Dropdown(gui.root);

            assert(session.valid());
            assert(gui.styles->title == &portaos::theme::title);
            assert(gui.styles->focus == &portaos::theme::focus);
            assert(label->set_size(224, 24) && label->set_text("Hello Lacon"));
            assert(label->add_style(*gui.styles->title) && label->add_style(*gui.styles->small));
            assert(label->style_value(P::TextFont).pointer == &small);
            assert(label->style_value(P::TextColor).color.to_rgb888() == 0xffa600);
            assert(slider->set_position(8, 92) && slider->set_size(224, 24));
            assert(button->set_position(76, 282) && button->set_size(88, 30));
            assert(slider->add_style(*gui.styles->row));
            assert(slider->add_style(*gui.styles->focus, { lacon::Part::Main, lacon::State::Focused }));
            assert(button->add_style(*gui.styles->button));
            assert(button->add_style(*gui.styles->focus, { lacon::Part::Main, lacon::State::Focused }));
            assert(slider->add_event_handler<&State::changed>(lacon::EventCode::ValueChanged, &state));
            assert(button->add_event_handler<&State::clicked>(lacon::EventCode::Clicked, &state));
            assert(button->add_event_handler<&State::press_lost>(lacon::EventCode::PressLost, &state));
            slider->set_range(0, 9);
            assert(gui.group->add(*slider) && gui.group->add(*button) && gui.group->focus(*slider));
            assert(session.refresh());
            assert(session.feed({ 3, 1 }) && session.feed({ 3, 0 }));
            assert(slider->value() == 1 && state.changes == 1 && gui.group->focused() == slider);
            assert(session.feed({ 5, 1 }) && gui.group->focused() == button);
            assert(session.feed({ 4, 1 }) && session.feed({ 4, 0 }) && state.clicks == 1);
            assert(session.feed({ 5, -1 }) && gui.group->focused() == slider);
            assert(session.feed({ 2, 1 }) && session.feed({ 2, 0 }));
            assert(slider->value() == 0 && state.changes == 2);

            // All compiled widget types are available, without a factory enum.
            lacon::Object *others[] = {
                new lacon::Image(gui.root),
                new lacon::Textarea(gui.root),
                new lacon::Keyboard(gui.root),
                new lacon::Table(gui.root),
                new lacon::Spinbox(gui.root),
                new lacon::Switch(gui.root),
                new lacon::Spectrum(gui.root),
                new lacon::Waterfall(gui.root)
            };

            for (auto *object : others)
                delete object; // App-side delete uses the same ownership contract.

            // Popup belongs to the outer root; Dropdown must release it too.
            assert(dropdown->set_position(8, 180) && dropdown->set_size(200, 30));
            assert(dropdown->set_options("One\nTwo") && dropdown->open());
            assert(root.last_child() != gui.root);
            assert(session.refresh());
            assert(gui.group->focus(*button) && session.feed({ 4, 1 }));
        }

        assert(!session.valid() && !root.first_child());
        assert(!session.api().group->focused() && state.lost == 0);
        session.api().close(session.api().cookie); // Idempotent kernel fallback.
        assert(display.refresh());

        const auto background = lacon::Color::hex(0x040a1b).to_rgb565();

        for (auto pixel : output.pixels)
            assert(pixel == background);
    }
}
