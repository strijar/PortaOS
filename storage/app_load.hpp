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

// Maps an app segment with validated metadata to writable memory. All mappings are
// resolved before the first write. The target must not alias firmware state,
// the reader, or another segment. Host tests use bounded backing arrays.

using Map = uint8_t *(*) (void *, uint32_t address, uint32_t size);

// Two full reads, identical metadata, CRC on each pass. No code execution.
// On failure image is empty; app RAM may contain partial data and must not run.
// verify=false: metadata validation followed by a single payload read, no CRC/readback.
// BSS is zeroed after successful loading. File is closed on return.

Error load(Fat &volume, const Fat::Entry &file, uint32_t hot_end, Map map, void *target, Image &image, const uint8_t *build_id = nullptr, bool verify = true) noexcept;

}
