#include "font/bitmap_font.hpp"
#include "font/font.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>

// Every compressed alpha level, including XOR rows. Distinct adjacent samples
// encode directly as RLE literals; the real Montserrat runs are covered by refresh.
static void check(uint8_t bpp, lacon::FontBitmapFormat format) {
    const unsigned levels = 1u << bpp;
    uint8_t        bitmap[16] = {};
    unsigned       bit = 0;

    for (unsigned y = 0; y < 2; ++y) {
        for (unsigned x = 0; x < levels; ++x) {
            const unsigned value = (x + y) % levels;

            for (unsigned n = bpp; n > 0; --n, ++bit)
                bitmap[bit / 8] |= ((value >> (n - 1)) & 1u) << (7 - bit % 8);
        }
    }

    const lacon::BitmapGlyph glyphs[] = {
        {},
        { 0, 16, uint16_t(levels), 2, 0, 0 }
    };
    const lacon::FontCmap       cmap = { 'A', 1, 1, nullptr, nullptr, 0, lacon::FontCmapType::Format0Tiny };
    const lacon::BitmapFontData data = { bitmap, (bit + 7) / 8, glyphs, 2, &cmap, 1, nullptr, nullptr, 16, bpp, format, 0, 2, 0 };
    lacon::Font                 font(data);
    lacon::Glyph                glyph;

    assert(font.valid() && font.glyph('A', 0, glyph, true));
    assert(glyph.width == int(levels) && glyph.height == 2 && glyph.pitch == int(levels));

    for (unsigned y = 0; y < 2; ++y) {
        for (unsigned x = 0; x < levels; ++x) {
            unsigned value = (x + y) % levels;

            if (y && format == lacon::FontBitmapFormat::Compressed)
                value ^= x;

            // LVGL's 3 bpp mapping is not uniformly rounded (6 maps to 218).
            const uint8_t  alpha3[] = { 0, 36, 73, 109, 146, 182, 218, 255 };
            const unsigned expected = bpp == 3 ? alpha3[value] : value * 255 / (levels - 1);

            assert(glyph.bitmap[y * glyph.pitch + x] == expected);
        }
    }

    lacon::BitmapFontData truncated = data;

    truncated.bitmap_size = 1;

    lacon::Font  broken(truncated);
    lacon::Glyph unchanged;

    unchanged.advance = 123;
    assert(broken.valid() && !broken.glyph('A', 0, unchanged, true));
    assert(unchanged.advance == 123 && unchanged.bitmap == nullptr);
}

int main() {
    for (uint8_t bpp : { 2, 3, 4 }) {
        check(bpp, lacon::FontBitmapFormat::Compressed);
        check(bpp, lacon::FontBitmapFormat::CompressedNoPrefilter);
    }

    std::puts("compressed alpha: 2/3/4 bpp, XOR/no prefilter, truncated streams passed");
}
