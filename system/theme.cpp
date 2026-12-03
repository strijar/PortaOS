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

#include "theme.hpp"

namespace portaos::theme {

lacon::Style screen, title, small, button, focus, pressed, row;

bool init(lacon::Font &normal_font, lacon::Font &small_font) noexcept {
    static bool ready = false;

    if (ready)
        return true;

    using P = lacon::StyleProperty;
    using C = lacon::Color;

    // Style storage is allocated once at screen startup, not per widget.

    ready =
        screen.set(P::BgColor, C::hex(0x040a1b)) &&
        screen.set(P::BgOpacity, 255) &&
        screen.set(P::TextColor, C::hex(0xffcf85)) &&
        screen.set(P::TextFont, &normal_font) &&
        row.set(P::BgColor, C::hex(0x141f36)) &&
        row.set(P::BgOpacity, 255) &&
        title.set(P::TextColor, C::hex(0xffa600)) &&
        small.set(P::TextFont, &small_font) &&
        button.set(P::BgColor, C::hex(0x141f36)) &&
        button.set(P::BgOpacity, 255) &&
        button.set(P::TextColor, C::hex(0xffcf85)) &&
        button.set(P::TextAlign, int32_t(lacon::TextAlign::Center)) &&
        button.set(P::BorderWidth, int32_t(0)) &&
        button.set(P::Radius, int32_t(0)) &&
        focus.set(P::BgColor, C::hex(0xffd18b)) &&
        focus.set(P::TextColor, C::hex(0x131e35)) &&
        pressed.set(P::BgColor, C::hex(0x5d769a)) &&
        pressed.set(P::TextColor, C::hex(0xffffff));

    return ready;
}

}
