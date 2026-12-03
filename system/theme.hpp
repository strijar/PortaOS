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

#include "core/style.hpp"
#include "font/font.hpp"

namespace portaos::theme {

// Shared static lifetime; configured once, attached by reference to widgets.
// Palette source: brass_gui/rootfs/usr/share/brass/python/style.py.

extern lacon::Style screen, title, small, button, focus, pressed, row;

bool                init(lacon::Font &normal_font, lacon::Font &small_font) noexcept;

}
