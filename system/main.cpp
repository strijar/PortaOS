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

#include "boards/h4m/lcd.hpp"
#include "platform/lpc4320/platform.hpp"

#include "sd_browser.hpp"
#include "display/display.hpp"
#include "core/object.hpp"
#include "fonts/fonts.hpp"

namespace {

alignas(4) uint8_t pixels[240 * 8 * 2];

class LcdOutput : public lacon::DisplayOutput {
  public:
    bool flush(const lacon::Area &area, const lacon::DrawBuffer &buffer, lacon::Point origin) noexcept override {
        if (buffer.format() != lacon::ColorFormat::RGB565 || area.empty() ||
            area.x1 < 0 || area.y1 < 0 || area.x2 >= 240 || area.y2 >= 320 ||
            area.x1 < origin.x || area.y1 < origin.y ||
            uint32_t(area.x2 - origin.x) >= buffer.width() || uint32_t(area.y2 - origin.y) >= buffer.height())
            return false;

        portaos::lcd::window(area.x1, area.y1, area.x2, area.y2);

        for (int y = area.y1; y <= area.y2; ++y) {
            const uint8_t *source = buffer.pixel(area.x1 - origin.x, y - origin.y);

            portaos::lcd::pixels(source, size_t(area.width()));
        }

        return true; // Bus transfer complete, not a claim of visual verification.
    }
};

[[noreturn]] void gui() {
    lacon::Font       font(portaos::jetbrains_16);
    lacon::Object     root;
    lacon::DrawBuffer buffer;
    LcdOutput         output;

    if (!font.valid() || !root.set_size(240, 320) ||
        !buffer.attach(pixels, sizeof(pixels), 240, 8, lacon::ColorFormat::RGB565))
        portaos::stop(0xe004);

    lacon::Display display(root, buffer, output, lacon::Size { 240, 320 });

    if (!display.valid())
        portaos::stop(0xe005);

    sd_browser(root, font, display);
}

}

extern "C" int app_main() {
    portaos_status = 1;

    if (!portaos::platform_init())
        portaos::stop(0xe001);

    portaos_status = 2;

    if (!portaos::lcd::init())
        portaos::stop(0xe002);

    portaos_status = 3;

    gui();
}
