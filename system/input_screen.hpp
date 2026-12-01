#pragma once

#include "render_profile.hpp"

#include "platform/lpc4320/platform.hpp"
#include "core/group.hpp"
#include "widgets/button.hpp"
#include "widgets/label.hpp"
#include <cstdio>
#include <cstring>
#include <new>

namespace portaos {

class InputScreen {
  public:
    bool init(lacon::Object &root, lacon::Font &font, lacon::Font &small, lacon::Group &group) noexcept {
        key_ = label(root, font, "Key: -", 76);
        turn_ = counter(root, font, "Turn:", 112);
        down_ = counter(root, font, "Down:", 148);
        up_ = counter(root, font, "Up:", 184);
        click_ = counter(root, font, "Click:", 220);
        timing_ = label(root, small, core_mhz == 96 ? "96 MHz S/O/F" : "12 MHz S/O/F", 0);

#if PORTAOS_XIP
        detail_ = label(root, small, "D/L/P ms", 36);
#else
        detail_ = label(root, small, "D/L ms P us", 36);
#endif

        auto *button = new (std::nothrow) lacon::Button(&root);

        return timing_ && detail_ && key_ && turn_ && down_ && up_ && click_ && button &&
               button->set_position(8, 260) && button->set_size(224, 48) &&
               button->set_local_style(lacon::StyleProperty::BgOpacity, 255) &&
               button->set_local_style(lacon::StyleProperty::BgColor, lacon::Color::hex(0x305070)) &&
               button->set_local_style(lacon::StyleProperty::BgColor, lacon::Color::hex(0x308050), { lacon::Part::Main, lacon::State::Pressed }) &&
               label(*button, font, "Select", 15) &&
               button->add_event_handler<&InputScreen::key>(lacon::EventCode::Key, this) &&
               button->add_event_handler<&InputScreen::down>(lacon::EventCode::Pressed, this) &&
               button->add_event_handler<&InputScreen::up>(lacon::EventCode::Released, this) &&
               button->add_event_handler<&InputScreen::click>(lacon::EventCode::Clicked, this) &&
               group.add(*button) && group.focus(*button);
    }

    void turn(int delta) noexcept {
        // Bound diagnostics so text stays in the small screen and integers cannot overflow.
        turns_ += delta;

        if (turns_ > 99999 || turns_ < -99999)
            turns_ = 0;

        number(*turn_, turns_);
    }

    void memory(uint32_t heap, uint32_t stack) noexcept {
        timing_line(*timing_, "Heap %lu B", heap, 0, 0);
        timing_line(*detail_, "Stack %lu B", stack, 0, 0);
    }

    void timing(uint32_t total_cycles, uint32_t flush_cycles, const RenderProfile &profile) noexcept {
        constexpr uint32_t scale = core_mhz * 1000;
        const uint32_t     other = total_cycles - flush_cycles - profile.software;

        timing_line(*timing_, "S%lu O%lu F%lu", profile.software / scale, other / scale, flush_cycles / scale);

#if PORTAOS_XIP
        timing_line(*detail_, "D%lu L%lu P%lu", profile.decode / scale, profile.layout / scale, (other - profile.layout) / scale);
#else
        timing_line(*detail_, "D%lu L%lu P%lu", profile.decode / scale, profile.layout / scale, (other - profile.layout) / core_mhz);
#endif
    }

  private:
    static void timing_line(lacon::Label &label, const char *format, uint32_t a, uint32_t b, uint32_t c) noexcept {
        char text[48];

        std::snprintf(text, sizeof(text), format, static_cast<unsigned long>(a), static_cast<unsigned long>(b), static_cast<unsigned long>(c));

        if (std::strcmp(label.text(), text) != 0 && !label.set_text(text))
            stop(0xe004);
    }

    static lacon::Label *label(lacon::Object &parent, lacon::Font &font, const char *text, int y) noexcept {
        auto *item = new (std::nothrow) lacon::Label(&parent);

        if (!item || !item->set_font(font) || !item->set_text(text) ||
            !item->set_position(8, y) || !item->set_size(216, 36) ||
            !item->set_local_style(lacon::StyleProperty::TextColor, lacon::Color::hex(0xffffff)))
            return nullptr;

        return item;
    }

    static lacon::Label *counter(lacon::Object &parent, lacon::Font &font, const char *prefix, int y) noexcept {
        auto *caption = label(parent, font, prefix, y);
        auto *value = label(parent, font, "0", y);

        if (!caption || !value || !caption->set_size(92, 36) ||
            !value->set_position(108, y) || !value->set_size(116, 36))
            return nullptr;

        return value;
    }

    static void number(lacon::Label &item, int value) noexcept {
        char text[24];

        std::snprintf(text, sizeof(text), "%d", value);

        if (!item.set_text(text))
            portaos::stop(0xe004);
    }

    void key(lacon::Event &event) noexcept {
        const char *text = "Key: ?";

        switch (lacon::Key(event.key())) {
            case lacon::Key::Right:
                text = "Key: RIGHT";
                break;

            case lacon::Key::Left:
                text = "Key: LEFT";
                break;

            case lacon::Key::Down:
                text = "Key: DOWN";
                break;

            case lacon::Key::Up:
                text = "Key: UP";
                break;

            case lacon::Key::Enter:
                text = "Key: SELECT";
                break;

            default:
                break;
        }

        if (std::strcmp(key_->text(), text) != 0 && !key_->set_text(text))
            portaos::stop(0xe004);
    }

    void down(lacon::Event &) noexcept {
        presses_ = (presses_ + 1) % 100000;
        number(*down_, presses_);
    }

    void up(lacon::Event &) noexcept {
        releases_ = (releases_ + 1) % 100000;
        number(*up_, releases_);
    }

    void click(lacon::Event &) noexcept {
        clicks_ = (clicks_ + 1) % 100000;
        number(*click_, clicks_);
    }

    lacon::Label *key_ = nullptr;
    lacon::Label *timing_ = nullptr;
    lacon::Label *detail_ = nullptr;
    lacon::Label *turn_ = nullptr;
    lacon::Label *down_ = nullptr;
    lacon::Label *up_ = nullptr;
    lacon::Label *click_ = nullptr;
    int           turns_ = 0;
    int           presses_ = 0;
    int           releases_ = 0;
    int           clicks_ = 0;
};

}
