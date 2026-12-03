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
