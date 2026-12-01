#include "system/theme.hpp"
#include "fonts/fonts.hpp"
#include "widgets/label.hpp"
#include "widgets/button.hpp"
#include "core/group.hpp"
#include "system/controls_keyboard.hpp"
#include <initializer_list>
#include <cassert>

int main() {
    lacon::Font               normal(portaos::jetbrains_16), small(portaos::jetbrains_12);
    lacon::Object             root;
    lacon::Button             button(&root);
    lacon::Label              caption(&button);
    lacon::Group              group;
    portaos::ControlsKeyboard keyboard(group);
    using P = lacon::StyleProperty;

    assert(portaos::theme::init(normal, small));
    const auto count = portaos::theme::screen.size();

    assert(portaos::theme::init(normal, small));
    assert(portaos::theme::screen.size() == count);
    assert(root.add_style(portaos::theme::screen));
    assert(root.style_value(P::BgColor).color.to_rgb888() == 0x040a1b);
    assert(button.add_style(portaos::theme::button));
    assert(button.add_style(portaos::theme::focus, { lacon::Part::Main, lacon::State::Focused }));
    assert(button.add_style(portaos::theme::pressed, { lacon::Part::Main, lacon::State::Pressed }));
    assert(caption.add_style(portaos::theme::small));
    assert(caption.set_text("Rescan"));
    assert(caption.style_value(P::TextFont).pointer == &small);
    assert(caption.style_value(P::TextColor).color.to_rgb888() == 0xffcf85);
    assert(group.add(button) && group.focus(button));
    assert(caption.style_value(P::TextColor).color.to_rgb888() == 0x131e35);
    assert(keyboard.feed({ 4, 1 }));
    assert(caption.style_value(P::TextColor).color.to_rgb888() == 0xffffff);
    assert(keyboard.feed({ 4, 0 }));
    assert(caption.style_value(P::TextColor).color.to_rgb888() == 0x131e35);

    // All status/error text fits the actual small-font columns.
    for (const char *text : { "Root / short names / read only", "CMD41 / FFFFFFFF", "Select Rescan to retry", "Invalid FAT volume", "Need SDHC / SDXC" }) {
        lacon::TextDescriptor descriptor;
        lacon::Size           size;

        descriptor.font = &small;
        descriptor.text = text;
        descriptor.wrap = false;
        assert(lacon::measure_text(descriptor, 224, size) && size.width <= 224 && size.height <= 18);
    }
}
