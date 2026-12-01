#include "fonts/fonts.hpp"
#include "font/font.hpp"
#include "draw/draw.hpp"
#include <cassert>
#include <initializer_list>

namespace {

void check(const lacon::BitmapFontData &data) {
    lacon::Font font(data);

    assert(font.valid());
    assert(font.line_height() == data.line_height);

    for (unsigned id = 1; id < data.glyph_count; ++id) {
        const unsigned codepoint = id == 96 ? 176 : id + 31;
        const auto    &source = data.glyphs[id];
        lacon::Glyph   glyph;

        assert(font.glyph(codepoint, 0, glyph, true));
        assert(glyph.width == source.width && glyph.height == source.height);
        assert(glyph.offset_x == source.offset_x && glyph.offset_y == source.offset_y);
        assert(glyph.advance == int((source.advance + 8) / 16));

        // Compare every decoded pixel, including odd widths and descenders.
        for (int y = 0; y < glyph.height; ++y) {
            for (int x = 0; x < glyph.width; ++x) {
                const unsigned pixel = y * glyph.width + x;
                const unsigned packed = data.bitmap[source.bitmap_index + pixel / 2];
                const unsigned alpha = ((packed >> (pixel % 2 ? 0 : 4)) & 15) * 17;

                assert(glyph.bitmap[y * glyph.pitch + x] == alpha);
            }
        }
    }

    lacon::Glyph missing;

    assert(font.glyph(0x410, 0, missing, true) && missing.advance == 0);
}

}

int main() {
    check(portaos::jetbrains_12);
    check(portaos::jetbrains_16);

    lacon::Font small(portaos::jetbrains_12);

    for (const char *text : { "Heap 16384 B", "Stack 8192 B", "S99999 O99999 F99999", "D99999 L99999 P99999" }) {
        lacon::TextDescriptor descriptor;
        lacon::Size           size;

        descriptor.font = &small;
        descriptor.text = text;
        descriptor.wrap = false;
        assert(lacon::measure_text(descriptor, 216, size));
        assert(size.width <= 216 && size.height <= 36);
    }
}
