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

#include "app_load.hpp"

namespace portaos::app {

namespace {

bool read(void *context, uint8_t *buffer, size_t count) {
    auto  &volume = *static_cast<Fat *>(context);
    size_t actual = 0;

    return volume.read(buffer, count, actual) && actual == count;
}

}

Error load(Fat &volume, const Fat::Entry &file, uint32_t hot_end, Map map, void *target, Image &image, const uint8_t *build_id) noexcept {
    image = {};
    volume.close();

    if (!map)
        return Error::Range;

    if (!volume.open(file))
        return Error::Io;

    const Error result = load_elf(read, &volume, file.size, hot_end, map, target, image, build_id);

    volume.close();
    return result;
}

}
