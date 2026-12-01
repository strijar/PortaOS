#pragma once

#include "app_image.hpp"
#include "fat.hpp"

namespace portaos::app {

// Maps a fully validated app segment to writable memory. All mappings are
// resolved before the first write. The target must not alias firmware state,
// the reader, or another segment. Host tests use bounded backing arrays.

using Map = uint8_t *(*) (void *, uint32_t address, uint32_t size);

// Two full reads, identical metadata, CRC on each pass. No code execution.
// On failure image is empty; app RAM may contain partial data and must not run.
// BSS is zeroed only after the second CRC succeeds. File is closed on return.

Error load(Fat &volume, const Fat::Entry &file, uint32_t hot_end, Map map, void *target, Image &image, const uint8_t *build_id = nullptr) noexcept;

}
