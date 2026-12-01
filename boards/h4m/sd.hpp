#pragma once

#include <cstdint>

namespace portaos::sd {

enum class Error { None,
                   NoCard,
                   Timeout,
                   Controller,
                   Response,
                   Unsupported,
                   Range,
                   Data };
struct Status {
    Error    error = Error::None;
    uint32_t command = 0;
    uint32_t detail = 0;
    uint32_t sectors = 0;
};

// First bring-up: SD v2 high-capacity cards, native 1-bit, 400 kHz, PIO.
// No erase/write commands, DMA or SD interrupts. DWT must already be running.

bool          init() noexcept;
bool          read(uint32_t sector, uint8_t *buffer) noexcept; // Exactly 512 bytes.
const Status &status() noexcept;
const char   *error_text() noexcept;

}
