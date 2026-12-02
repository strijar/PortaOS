#pragma once

#include <cstdint>

namespace portaos::rf_bus {

// M0 pre-r6 VAA/clocks/SSP1 and verified MAX2837 initialization in standby.
// prepare_rx tunes 100..1000 MHz with Fs/4 offset and Q_INVERT.
// It leaves MAX2837 standby/ADC shutdown; compatible CPLD is a prerequisite.
// Prepare/stop require parked M4. SPI completion does not prove chip presence.
int32_t prepare() noexcept;
int32_t prepare_rx(uint32_t frequency, uint32_t lna_db, uint32_t vga_db) noexcept;
// Live RX only; caller mutes, then requests DMR reset after success.
// Failure does not stop clocks/DMA: caller must park M4 before stop().
int32_t retune_rx(uint32_t frequency, uint32_t lna_db, uint32_t vga_db) noexcept;
bool    enable_rx() noexcept; // Only after successful prepare_rx, M4 still parked.
bool    stop() noexcept;
bool    max_read(uint8_t address, uint16_t &value) noexcept;
bool    max_write(uint8_t address, uint16_t value) noexcept;

// Internal RX-only mode controls; false means standby, not shutdown.
bool max_rx(bool receive) noexcept;
void max_shutdown() noexcept;
bool adc_receive(bool enable) noexcept;
bool mixer_transfer(bool read, uint8_t address, uint16_t &value) noexcept;
bool mixer_reset() noexcept;
void mixer_hold_reset() noexcept;

}
