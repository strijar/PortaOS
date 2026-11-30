#pragma once

#include <cstdint>

struct RenderProfile {
    uint32_t software = 0;
    uint32_t decode = 0; // Rasterized bitmap glyph lookup + decode, inside software only.
    uint32_t fill = 0;
    uint32_t glyph = 0;
    uint32_t layout = 0; // Outermost update_layout, excluding software rendering.
};

extern RenderProfile render_profile;
