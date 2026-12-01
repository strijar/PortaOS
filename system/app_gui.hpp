#pragma once

#include "app_abi.hpp"
#include "core/object.hpp"
#include "controls_keyboard.hpp"
#include "display/display.hpp"
#include <memory>

namespace portaos {

class AppGui {
  public:
    using Pump = bool (*)(void *);
    AppGui(lacon::Object &root, lacon::Display &display, Pump pump) noexcept;
    ~AppGui() noexcept;
    AppGui(const AppGui &) = delete;
    AppGui &operator=(const AppGui &) = delete;

    const app::Gui &api() const noexcept {
        return api_;
    }

    bool valid() const noexcept {
        return screen_ && keyboard_.valid();
    }

    bool feed(controls::Event event) noexcept {
        return valid() && keyboard_.feed(event);
    }

    bool refresh() noexcept {
        return valid() && display_.refresh();
    }

  private:
    static void                    close(void *) noexcept;
    lacon::Display                &display_;
    lacon::Group                   group_;
    ControlsKeyboard               keyboard_;
    std::unique_ptr<lacon::Object> screen_;
    app::Gui                       api_;
};

}
