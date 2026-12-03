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

#include "render_profile.hpp"
#include "platform/lpc4320/platform.hpp"
#include "draw/draw.hpp"
#include "font/font.hpp"
#include "core/object.hpp"

#if PORTAOS_HOST_PROFILE
#include <chrono>
#define FONT_ABI  "_ZNK5lacon4Font12bitmap_glyphEjjRNS_5GlyphEb"
#define GLYPH_ABI "_ZN5lacon11blend_glyphERNS_10DrawBufferERKNS_4AreaES4_RKNS_5GlyphEllNS_5ColorEh"
#else
#define FONT_ABI  "_ZNK5lacon4Font12bitmap_glyphEmmRNS_5GlyphEb"
#define GLYPH_ABI "_ZN5lacon11blend_glyphERNS_10DrawBufferERKNS_4AreaES4_RKNS_5GlyphExxNS_5ColorEh"
#endif

RenderProfile render_profile;

namespace {

bool inside_software = false;
bool inside_layout = false;

uint32_t ticks() noexcept {
#if PORTAOS_HOST_PROFILE
    const auto now = std::chrono::steady_clock::now();
    const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(now.time_since_epoch());

    return uint32_t(ns.count());
#else
    return portaos::cycle_count();
#endif
}

}

namespace lacon {

struct DrawTask;

}

// Linker wrappers are diagnostic, pinned to Lacon's ABI; no library changes.
extern "C" bool __real__ZN5lacon6Object13update_layoutEv(lacon::Object &) noexcept;

extern "C" bool __wrap__ZN5lacon6Object13update_layoutEv(lacon::Object &object) noexcept {
    if (inside_layout || inside_software)
        return __real__ZN5lacon6Object13update_layoutEv(object);

    const uint32_t start = ticks();

    inside_layout = true;

    const bool success = __real__ZN5lacon6Object13update_layoutEv(object);

    inside_layout = false;
    render_profile.layout += ticks() - start;
    return success;
}

extern "C" bool __real__ZN5lacon15render_softwareERNS_5LayerE(lacon::Layer &) noexcept;

extern "C" bool __wrap__ZN5lacon15render_softwareERNS_5LayerE(lacon::Layer &layer) noexcept {
    const uint32_t start = ticks();

    inside_software = true;

    const bool success = __real__ZN5lacon15render_softwareERNS_5LayerE(layer);

    inside_software = false;
    render_profile.software += ticks() - start;
    return success;
}

extern "C" bool real_font(const lacon::Font *, uint32_t, uint32_t, lacon::Glyph &, bool) noexcept asm("__real_" FONT_ABI);
extern "C" bool wrapped_font(const lacon::Font *, uint32_t, uint32_t, lacon::Glyph &, bool) noexcept asm("__wrap_" FONT_ABI);

extern "C" bool wrapped_font(const lacon::Font *font, uint32_t letter, uint32_t next, lacon::Glyph &glyph, bool rasterize) noexcept {
    if (!inside_software || !rasterize)
        return real_font(font, letter, next, glyph, rasterize);

    const uint32_t start = ticks();
    const bool     success = real_font(font, letter, next, glyph, rasterize);

    render_profile.decode += ticks() - start;
    return success;
}

extern "C" void real_fill(lacon::DrawBuffer &, const lacon::Area &, const lacon::DrawTask &, lacon::Color, uint8_t) noexcept
    asm("__real__ZN5lacon10blend_fillERNS_10DrawBufferERKNS_4AreaERKNS_8DrawTaskENS_5ColorEh");
extern "C" void wrapped_fill(lacon::DrawBuffer &, const lacon::Area &, const lacon::DrawTask &, lacon::Color, uint8_t) noexcept
    asm("__wrap__ZN5lacon10blend_fillERNS_10DrawBufferERKNS_4AreaERKNS_8DrawTaskENS_5ColorEh");

extern "C" void wrapped_fill(lacon::DrawBuffer &buffer, const lacon::Area &bounds, const lacon::DrawTask &task, lacon::Color color, uint8_t opacity) noexcept {
    const uint32_t start = ticks();

    real_fill(buffer, bounds, task, color, opacity);

    if (inside_software)
        render_profile.fill += ticks() - start;
}

extern "C" void real_glyph(lacon::DrawBuffer &, const lacon::Area &, const lacon::Area &, const lacon::Glyph &, int64_t, int64_t, lacon::Color, uint8_t) noexcept asm("__real_" GLYPH_ABI);
extern "C" void wrapped_glyph(lacon::DrawBuffer &, const lacon::Area &, const lacon::Area &, const lacon::Glyph &, int64_t, int64_t, lacon::Color, uint8_t) noexcept asm("__wrap_" GLYPH_ABI);

extern "C" void wrapped_glyph(lacon::DrawBuffer &buffer, const lacon::Area &bounds, const lacon::Area &clip, const lacon::Glyph &glyph, int64_t x, int64_t y, lacon::Color color, uint8_t opacity) noexcept {
    const uint32_t start = ticks();

    real_glyph(buffer, bounds, clip, glyph, x, y, color, opacity);

    if (inside_software)
        render_profile.glyph += ticks() - start;
}
