/*
 * Copyright (C) 2026 Belousov Oleg aka R1CBU
 *
 * This file is part of PortaOS.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2, or (at your option)
 * any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; see the file COPYING.  If not, write to
 * the Free Software Foundation, Inc., 51 Franklin Street,
 * Boston, MA 02110-1301, USA.
 */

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
