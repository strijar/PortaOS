#include "app_gui.hpp"
#include "theme.hpp"
#include <new>

namespace portaos {

namespace {

const app::Styles styles { &theme::screen, &theme::title, &theme::small, &theme::button, &theme::focus, &theme::pressed, &theme::row };

}

AppGui::AppGui(lacon::Object &root, lacon::Display &display, Pump pump) noexcept
    : display_(display), keyboard_(group_), screen_(new(std::nothrow) lacon::Object(&root)),
      api_ { screen_.get(), &group_, &styles, this, pump, close } {
    if (screen_ && !screen_->set_size(240, 320))
        close(this);
}

AppGui::~AppGui() noexcept {
    close(this);
}

void AppGui::close(void *cookie) noexcept {
    auto &self = *static_cast<AppGui *>(cookie);

    // Delete first: Object destruction detaches input without sending PressLost
    // to a callback whose context might already have gone out of scope.

    self.screen_.reset();
    self.keyboard_.reset();
    self.api_.root = nullptr;
}

}
