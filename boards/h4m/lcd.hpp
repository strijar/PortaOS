#pragma once

#include <cstdint>
#include <cstddef>

namespace portaos::lcd {

bool    init() noexcept;
void    window(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2) noexcept;
void    pixel(uint16_t value) noexcept;
void    pixels(const uint8_t *rgb565, size_t count) noexcept;
void    audio_reset(bool active) noexcept;
void    backlight(bool enabled) noexcept;
void    color_bars() noexcept;
uint8_t read_controls() noexcept;

}
