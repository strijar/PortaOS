#pragma once

#include "core/style.hpp"
#include "font/font.hpp"

namespace portaos::theme {

// Shared static lifetime; configured once, attached by reference to widgets.
// Palette source: brass_gui/rootfs/usr/share/brass/python/style.py.

extern lacon::Style screen, title, small, button, focus, pressed, row;

bool                init(lacon::Font &normal_font, lacon::Font &small_font) noexcept;

}
