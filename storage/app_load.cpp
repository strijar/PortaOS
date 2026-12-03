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
#include <cstring>

namespace portaos::app {

namespace {

struct Transfer {
    Fat     &volume;
    Image    plan {};
    uint8_t  metadata[HeaderSize + MaxSegments * SegmentSize] {};
    uint8_t *destinations[MaxSegments] {};
    uint32_t position = 0;
    bool     verify = true;
    bool     loading = false, changed = false, memory_error = false;
};

bool read(void *context, uint8_t *buffer, size_t count) {
    auto  &transfer = *static_cast<Transfer *>(context);
    size_t actual = 0;

    if (!transfer.volume.read(buffer, count, actual) || actual != count)
        return false;

    const uint32_t position = transfer.position;
    const uint32_t end = position + uint32_t(count);
    const uint32_t metadata_size = transfer.loading ? HeaderSize + transfer.plan.count * SegmentSize : sizeof(transfer.metadata);

    if (position < metadata_size) {
        const size_t length = end < metadata_size ? count : metadata_size - position;

        if (!transfer.loading)
            std::memcpy(transfer.metadata + position, buffer, length);
        else if (std::memcmp(transfer.metadata + position, buffer, length)) {
            transfer.changed = true;
            return false;
        }
    }

    if (transfer.loading) {
        // Destination addresses always come from the first validated table.

        for (uint32_t i = 0; i < transfer.plan.count; ++i) {
            const auto    &segment = transfer.plan.segments[i];
            const uint32_t start = position > segment.offset ? position : segment.offset;
            const uint32_t segment_end = segment.offset + segment.file_size;
            const uint32_t stop = end < segment_end ? end : segment_end;

            if (start < stop) {
                auto       *destination = transfer.destinations[i] + (start - segment.offset);
                const auto *source = buffer + (start - position);

                std::memcpy(destination, source, stop - start);

                const volatile uint8_t *readback = destination;

                for (uint32_t j = 0; transfer.verify && j < stop - start; ++j) {
                    if (readback[j] != source[j]) {
                        transfer.memory_error = true;
                        return false;
                    }
                }
            }
        }
    }

    transfer.position = end;
    return true;
}

}

Error load(Fat &volume, const Fat::Entry &file, uint32_t hot_end, Map map, void *target, Image &image, const uint8_t *build_id, bool verify) noexcept {
    image = {};
    volume.close();

    if (!map)
        return Error::Range;

    if (!volume.open(file))
        return Error::Io;

    Transfer transfer { volume };

    transfer.verify = verify;

    Error result = validate(read, &transfer, file.size, hot_end, transfer.plan, build_id, verify);

    if (result == Error::None) {
        for (uint32_t i = 0; i < transfer.plan.count; ++i) {
            const auto &segment = transfer.plan.segments[i];

            transfer.destinations[i] = map(target, segment.address, segment.memory_size);

            if (!transfer.destinations[i]) {
                result = Error::Range;
                break;
            }
        }
    }

    if (result == Error::None && !verify) {
        uint8_t buffer[128];

        transfer.loading = true;

        while (transfer.position < file.size) {
            const size_t remaining = file.size - transfer.position;
            const size_t count = remaining < sizeof(buffer) ? remaining : sizeof(buffer);

            if (!read(&transfer, buffer, count)) {
                result = Error::Io;
                break;
            }
        }

        if (result == Error::None)
            image = transfer.plan;
    } else if (result == Error::None) {
        transfer.loading = true;
        transfer.position = 0;

        if (!volume.open(file))
            result = Error::Io;
        else
            result = validate(read, &transfer, file.size, hot_end, image, build_id);

        if (transfer.changed)
            result = Error::Changed;
        else if (transfer.memory_error)
            result = Error::Memory;
    }

    volume.close();

    if (result != Error::None) {
        image = {};
        return result;
    }

    for (uint32_t i = 0; i < image.count; ++i) {
        const auto &segment = image.segments[i];

        auto          *destination = transfer.destinations[i] + segment.file_size;
        const uint32_t size = segment.memory_size - segment.file_size;

        std::memset(destination, 0, size);

        const volatile uint8_t *readback = destination;

        for (uint32_t j = 0; verify && j < size; ++j) {
            if (readback[j]) {
                image = {};
                return Error::Memory;
            }
        }
    }

    return Error::None;
}

}
