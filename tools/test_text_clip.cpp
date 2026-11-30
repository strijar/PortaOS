#include "draw/draw.hpp"
#include "font/bitmap_font.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>

static unsigned raster_calls;

extern "C" bool real_glyph(const lacon::Font *, uint32_t, uint32_t, lacon::Glyph &, bool) noexcept
    asm("__real__ZNK5lacon4Font5glyphEjjRNS_5GlyphEb");
extern "C" bool wrapped_glyph(const lacon::Font *, uint32_t, uint32_t, lacon::Glyph &, bool) noexcept
    asm("__wrap__ZNK5lacon4Font5glyphEjjRNS_5GlyphEb");

extern "C" bool wrapped_glyph(const lacon::Font *font, uint32_t letter, uint32_t next, lacon::Glyph &glyph, bool rasterize) noexcept {
    raster_calls += rasterize;
    return real_glyph(font, letter, next, glyph, rasterize);
}

int main() {
    const uint8_t            bitmap[] = { 255, 254 }; // Fifteen opaque 1 bpp pixels.
    const lacon::BitmapGlyph glyphs[] = {
        {},
        { 0, 8 * 16, 5, 3, -1, -2 }
    };
    const lacon::FontCmap       cmap = { 'A', 1, 1, nullptr, nullptr, 0, lacon::FontCmapType::Format0Tiny };
    const lacon::BitmapFontData data = { bitmap, sizeof(bitmap), glyphs, 2, &cmap, 1, nullptr, nullptr, 16, 1, lacon::FontBitmapFormat::Plain, 0, 12, 3 };
    lacon::Font                 font(data);
    lacon::TextDescriptor       text;
    uint16_t                    pixels[32 * 16];
    lacon::DrawBuffer           buffer;

    text.text = "AA";
    text.font = &font;
    text.color = lacon::Color::hex(0xffffff);
    text.wrap = false;
    assert(buffer.attach(pixels, sizeof(pixels), 32, 16, lacon::ColorFormat::RGB565));

    const struct Case {
        lacon::Area clip;
        unsigned    calls;
    } cases[] = {
        {{ 0, 0, 31, 7 },     0}, // Above both glyphs, inside the text task.
        { { 8, 0, 9, 15 },    0}, // Between glyphs: x must still advance.
        { { 0, 11, 31, 15 },  0}, // Below descenders.
        { { 3, 8, 3, 8 },     1}, // Inclusive top/left edge.
        { { 14, 10, 14, 10 }, 1}, // Inclusive bottom/right edge.
        { { 0, 0, 31, 15 },   2}
    };

    for (const auto &test : cases) {
        std::memset(pixels, 0, sizeof(pixels));

        lacon::Layer layer(buffer);

        assert(layer.set_clip(test.clip) && layer.text({ 3, 0, 31, 15 }, text));
        raster_calls = 0;
        assert(lacon::render_software(layer));
        std::printf("raster calls: %u, expected %u\n", raster_calls, test.calls);
        std::fflush(stdout);
        assert(raster_calls == test.calls);

        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 32; ++x) {
                const bool ink = y >= 8 && y <= 10 && ((x >= 3 && x <= 6) || (x >= 10 && x <= 14));
                const bool visible = ink && x >= test.clip.x1 && x <= test.clip.x2 && y >= test.clip.y1 && y <= test.clip.y2;

                assert(pixels[y * 32 + x] == (visible ? 0xffff : 0));
            }
        }
    }
}
