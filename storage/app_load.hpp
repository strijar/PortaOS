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

#include "app_image.hpp"
#include "fat.hpp"

namespace portaos::app {

// Maps an app segment with validated bounds to writable memory. All mappings are
// resolved before the first write. The target must not alias firmware state,
// the reader, or another segment. Host tests use bounded backing arrays.

using Map = uint8_t *(*) (void *, uint32_t address, uint32_t size);

// ELF: one sequential pass, no CRC/readback; a valid PortaOS note is required
// before publishing image. Payload may be written before the note is checked.
// No code execution in the loader.
// On failure image is empty; app RAM may contain partial data and must not run.
// BSS is zeroed after successful loading. File is closed on return.

Error load(Fat &volume, const Fat::Entry &file, uint32_t hot_end, Map map, void *target, Image &image, const uint8_t *build_id = nullptr) noexcept;

// ELF stream starts at byte zero. No seek or whole-file buffer; on any failure
// image is empty and partially written application RAM must never be executed.
// hot_end/build_id come from the trusted kernel; null build_id is for fixtures.

Error load_elf(Reader read, void *source, uint32_t file_size, uint32_t hot_end, Map map, void *target, Image &image, const uint8_t *build_id = nullptr) noexcept;

}
