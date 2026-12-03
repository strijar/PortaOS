#pragma once

#include <cstdint>

namespace portaos::clock_bus {

// M0 I2C0, Si5351C address 0x60; serialized foreground only.

bool read(uint8_t address, uint8_t &value) noexcept;
bool write(uint8_t address, uint8_t value) noexcept;

}
