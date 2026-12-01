#include "boards/h4m/controls.hpp"
#include "system/controls_keyboard.hpp"
#include "widgets/button.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>

using portaos::controls::Decoder;
using portaos::controls::Event;

namespace {

void samples(Decoder &decoder, uint8_t raw, unsigned count) {
    while (count--)
        decoder.sample(raw);
}

void expect(Decoder &decoder, uint8_t button, int value) {
    Event event {};

    assert(decoder.pop(event));
    assert(event.button == button && event.value == value);
}

void empty(Decoder &decoder) {
    Event event {};

    assert(!decoder.pop(event));
}

void cycle(Decoder &decoder, bool forward) {
    const uint8_t cw[] = { 1, 3, 2, 0 };
    const uint8_t ccw[] = { 2, 3, 1, 0 };

    for (uint8_t phase : forward ? cw : ccw)
        decoder.sample(phase << 5);
}

struct Receiver {
    unsigned keys = 0;
    unsigned down = 0;
    unsigned up = 0;
    unsigned click = 0;
    unsigned lost = 0;
    uint32_t last = 0;

    void event(lacon::Event &event) {
        switch (event.code()) {
            case lacon::EventCode::Key:
                ++keys;
                last = event.key();
                break;

            case lacon::EventCode::Pressed:
                ++down;
                break;

            case lacon::EventCode::Released:
                ++up;
                break;

            case lacon::EventCode::Clicked:
                ++click;
                break;

            case lacon::EventCode::PressLost:
                ++lost;
                break;

            default:
                assert(false);
        }
    }
};

}

int main() {
    Decoder decoder;

    decoder.seed(0);

    // Chatter and short pulses do not become presses. Every button gets one
    // press/release after ten consecutive matching samples; held buttons do not repeat.
    for (uint8_t button = 0; button < 5; ++button) {
        const uint8_t raw = 1u << button;

        for (unsigned i = 0; i < 20; ++i) {
            decoder.sample(raw);
            decoder.sample(0);
        }

        samples(decoder, raw, 9);
        empty(decoder);
        decoder.sample(raw);
        expect(decoder, button, 1);
        samples(decoder, raw, 1000);
        empty(decoder);
        samples(decoder, 0, 9);
        empty(decoder);
        decoder.sample(0);
        expect(decoder, button, 0);
        empty(decoder);
    }

    // A held-at-boot button is reported only after debounce, not silently lost.
    decoder.seed(0x10);
    samples(decoder, 0x10, 10);
    expect(decoder, 4, 1);
    decoder.seed(0);

    for (unsigned i = 0; i < 1000; ++i) {
        cycle(decoder, true);
        expect(decoder, 5, 1);
        expect(decoder, 5, 1);
        empty(decoder);
        cycle(decoder, false);
        expect(decoder, 5, -1);
        expect(decoder, 5, -1);
        empty(decoder);
    }

    for (unsigned i = 0; i < 20; ++i) {
        decoder.sample(1u << 5);
        decoder.sample(0);
    }

    empty(decoder); // Single-transition bounce cancels.
    decoder.sample(1u << 5);
    decoder.sample(3u << 5);
    expect(decoder, 5, 1); // One detent forward, then one back.
    decoder.sample(1u << 5);
    decoder.sample(0);
    expect(decoder, 5, -1);
    empty(decoder);
    decoder.sample(3u << 5); // Impossible jump resets partial accumulation.
    decoder.sample(0);
    empty(decoder);
    cycle(decoder, true);
    expect(decoder, 5, 1);
    expect(decoder, 5, 1);
    empty(decoder);

    // Two transitions produce exactly one event from any seeded phase.
    const uint8_t phases[] = { 0, 1, 3, 2 };

    for (unsigned start = 0; start < 4; ++start) {
        for (int direction : { 1, -1 }) {
            const unsigned next_phase = (start + direction + 4) % 4;
            const unsigned end_phase = (start + 2 * direction + 4) % 4;

            decoder.seed(phases[start] << 5);
            decoder.sample(phases[next_phase] << 5);
            decoder.sample(phases[start] << 5); // Bounce before the detent.
            empty(decoder);
            decoder.sample(phases[next_phase] << 5);
            empty(decoder);
            decoder.sample(phases[end_phase] << 5);
            expect(decoder, 5, direction);
            samples(decoder, phases[end_phase] << 5, 20);
            empty(decoder);
        }
    }

    decoder.seed(0);
    decoder.sample(1u << 5);
    decoder.sample(2u << 5); // Invalid jump must discard the partial step.
    decoder.sample(0);
    empty(decoder);
    decoder.sample(1u << 5);
    expect(decoder, 5, 1);
    empty(decoder);
    decoder.seed(0);

    for (unsigned i = 0; i < 32; ++i)
        cycle(decoder, true);

    assert(decoder.overflow());

    for (unsigned i = 0; i < 63; ++i)
        expect(decoder, 5, 1);

    empty(decoder);
    decoder.seed(0);
    assert(!decoder.overflow());

    lacon::Button             button;
    lacon::Button             next;
    lacon::Button             previous;
    lacon::Group              group;
    portaos::ControlsKeyboard keyboard(group);
    Receiver                  receiver;

    assert(button.set_size(100, 40));
    assert(next.set_size(100, 40) && previous.set_size(100, 40));

    for (auto code : { lacon::EventCode::Key, lacon::EventCode::Pressed, lacon::EventCode::Released, lacon::EventCode::Clicked, lacon::EventCode::PressLost })
        assert(button.add_event_handler<&Receiver::event>(code, &receiver));

    assert(group.add(button) && group.add(next) && group.add(previous));
    assert(group.focus(button) && keyboard.valid());
    assert(keyboard.feed({ 4, 1 }));
    assert(receiver.down == 1 && receiver.up == 0 && receiver.click == 0);
    assert(keyboard.feed({ 5, 1 })); // Rotation while Select is held must not cancel it.
    assert(group.focused() == &button);
    assert(keyboard.feed({ 5, -1 }));
    assert(group.focused() == &button);
    assert(keyboard.feed({ 0, 1 })); // Additional held key is ignored.
    assert(keyboard.feed({ 0, 0 }));
    assert(receiver.keys == 1 && receiver.lost == 0);
    assert(keyboard.feed({ 4, 0 }));
    assert(receiver.up == 1 && receiver.click == 1);
    assert(keyboard.feed({ 4, 0 })); // Duplicate release cannot click twice.
    assert(receiver.up == 1 && receiver.click == 1);
    assert(keyboard.feed({ 5, 1 }));
    assert(group.focused() == &next);
    assert(keyboard.feed({ 5, -1 }));
    assert(group.focused() == &button);
    assert(keyboard.feed({ 5, -1 }));
    assert(group.focused() == &previous);
    assert(keyboard.feed({ 5, 1 }));
    assert(group.focused() == &button);
    assert(receiver.keys == 1); // Navigation changes focus, not arrow-key events.

    const lacon::Key expected[] = { lacon::Key::Right, lacon::Key::Left, lacon::Key::Down, lacon::Key::Up };

    for (uint8_t i = 0; i < 4; ++i) {
        assert(keyboard.feed({ i, 1 }));
        assert(receiver.last == uint32_t(expected[i]));
        assert(keyboard.feed({ i, 0 }));
    }

    assert(receiver.click == 1 && receiver.lost == 0);
    // Transition to another screen discards old input and held activation.
    assert(keyboard.feed({ 4, 1 }));
    keyboard.reset();
    assert(keyboard.feed({ 4, 0 }));
    assert(receiver.click == 1);
    assert(keyboard.feed({ 4, 1 }) && keyboard.feed({ 4, 0 }));
    assert(receiver.click == 2);

    {
        portaos::controls::Decoder fresh;
        portaos::controls::Event   event;

        fresh.seed(0);
        for (unsigned i = 0; i < 10; ++i)
            fresh.sample(16);
        for (unsigned i = 0; i < 40; ++i)
            cycle(fresh, true);
        assert(fresh.overflow());

        fresh.discard(16);
        assert(!fresh.pop(event) && !fresh.overflow());
        for (unsigned i = 0; i < 20; ++i)
            fresh.sample(16);
        assert(!fresh.pop(event));
        for (unsigned i = 0; i < 10; ++i)
            fresh.sample(0);
        assert(fresh.pop(event) && event.button == 4 && event.value == 0);
        for (unsigned i = 0; i < 10; ++i)
            fresh.sample(16);
        assert(fresh.pop(event) && event.button == 4 && event.value == 1);
    }

    std::puts("controls: debounce, quadrature, queue and Lacon events passed");
}
