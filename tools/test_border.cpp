#include "core/object.hpp"
#include "display/display.hpp"
#include <cassert>
#include <cstdio>

static unsigned border_colors;

extern "C" lacon::StyleValue real_style(const lacon::Object *, lacon::StyleProperty, lacon::Part) noexcept
    asm("__real__ZNK5lacon6Object11style_valueENS_13StylePropertyENS_4PartE");
extern "C" lacon::StyleValue wrapped_style(const lacon::Object *, lacon::StyleProperty, lacon::Part) noexcept
    asm("__wrap__ZNK5lacon6Object11style_valueENS_13StylePropertyENS_4PartE");

extern "C" lacon::StyleValue wrapped_style(const lacon::Object *object, lacon::StyleProperty property, lacon::Part part) noexcept {
    border_colors += property == lacon::StyleProperty::BorderColor;
    return real_style(object, property, part);
}

int main() {
    lacon::Object     object;
    uint16_t          pixels[16 * 16] = {};
    lacon::DrawBuffer buffer;

    assert(object.set_size(16, 16));
    assert(buffer.attach(pixels, sizeof(pixels), 16, 16, lacon::ColorFormat::RGB565));
    assert(object.set_local_style(lacon::StyleProperty::BorderColor, lacon::Color::hex(0xffffff)));

    {
        lacon::Layer layer(buffer);

        border_colors = 0;
        assert(object.on_draw(layer) && lacon::render_software(layer));
        std::printf("zero-width border: %u color lookups\n", border_colors);
        std::fflush(stdout);
        assert(border_colors == 0);

        for (auto pixel : pixels)
            assert(pixel == 0);
    }

    assert(object.set_local_style(lacon::StyleProperty::BorderWidth, 2));

    {
        lacon::Layer layer(buffer);

        border_colors = 0;
        assert(object.on_draw(layer) && lacon::render_software(layer));
        assert(border_colors == 1);

        for (unsigned y = 0; y < 16; ++y) {
            for (unsigned x = 0; x < 16; ++x)
                assert(pixels[y * 16 + x] == ((x < 2 || y < 2 || x >= 14 || y >= 14) ? 0xffff : 0));
        }
    }

    // Disabling the border must not bypass the existing side validation.
    assert(object.set_local_style(lacon::StyleProperty::BorderWidth, 0));
    assert(object.set_local_style(lacon::StyleProperty::BorderSide, 16));

    lacon::Layer invalid(buffer);

    assert(!object.on_draw(invalid));
}
