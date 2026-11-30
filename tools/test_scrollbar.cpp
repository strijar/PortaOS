#include "core/object.hpp"
#include "display/display.hpp"
#include <cassert>
#include <cstdio>

static unsigned scrollbar_queries;

extern "C" lacon::StyleValue real_style(const lacon::Object *, lacon::StyleProperty, lacon::Part) noexcept
    asm("__real__ZNK5lacon6Object11style_valueENS_13StylePropertyENS_4PartE");
extern "C" lacon::StyleValue wrapped_style(const lacon::Object *, lacon::StyleProperty, lacon::Part) noexcept
    asm("__wrap__ZNK5lacon6Object11style_valueENS_13StylePropertyENS_4PartE");

extern "C" lacon::StyleValue wrapped_style(const lacon::Object *object, lacon::StyleProperty property, lacon::Part part) noexcept {
    scrollbar_queries += part == lacon::Part::Scrollbar;
    return real_style(object, property, part);
}

class Sink : public lacon::DisplayOutput {
    bool flush(const lacon::Area &, const lacon::DrawBuffer &, lacon::Point) noexcept override {
        return true;
    }
};

int main() {
    lacon::Object     root;
    lacon::Object     child(&root);
    uint16_t          pixels[32 * 32] = {};
    lacon::DrawBuffer buffer;
    Sink              output;

    assert(root.set_size(32, 32) && child.set_size(64, 64));
    assert(root.set_local_style(lacon::StyleProperty::Width, 2, { lacon::Part::Scrollbar }));
    assert(root.set_local_style(lacon::StyleProperty::BgOpacity, 255, { lacon::Part::Scrollbar }));
    assert(root.set_local_style(lacon::StyleProperty::BgColor, lacon::Color::hex(0xffffff), { lacon::Part::Scrollbar }));
    assert(buffer.attach(pixels, sizeof(pixels), 32, 32, lacon::ColorFormat::RGB565));

    lacon::Display               display(root, buffer, output);
    const lacon::ScrollDirection directions[] = {
        lacon::ScrollDirection::None,
        lacon::ScrollDirection::Horizontal,
        lacon::ScrollDirection::Vertical,
        lacon::ScrollDirection::Both
    };

    // Both axes separately/together, then disabled again: no stale scrollbar.
    for (unsigned step = 0; step < 5; ++step) {
        const unsigned mode = step % 4;

        assert(root.set_scroll_direction(directions[mode]));
        display.invalidate();
        scrollbar_queries = 0;
        assert(display.refresh());

        if (!mode) {
            std::printf("disabled scrollbars: %u style queries\n", scrollbar_queries);
            std::fflush(stdout);
            assert(scrollbar_queries == 0);
        } else {
            assert(scrollbar_queries > 0);
        }

        const unsigned length = mode == 3 ? 15 : 16;

        for (unsigned y = 0; y < 32; ++y) {
            for (unsigned x = 0; x < 32; ++x) {
                const bool ink = ((mode & 1) && y >= 30 && x < length) || ((mode & 2) && x >= 30 && y < length);

                assert(pixels[y * 32 + x] == (ink ? 0xffff : 0));
            }
        }
    }
}
