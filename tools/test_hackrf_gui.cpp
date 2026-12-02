#include "system/app_gui.hpp"
#include "system/theme.hpp"
#include "fonts/fonts.hpp"
#include <cassert>
#include <csetjmp>
#include <sys/mman.h>

extern "C" int32_t app_entry(const portaos::app::Context *);

namespace {

std::jmp_buf   returned;
unsigned       scenario, stops, statuses, pumps;
lacon::Object *root;

class Output : public lacon::DisplayOutput {
  public:
    bool flush(const lacon::Area &, const lacon::DrawBuffer &, lacon::Point) noexcept override {
        return true;
    }
};

bool stop() {
    assert(!pumps);
    ++stops;
    return scenario != 4;
}

bool status(portaos::DspStatus *value) {
    assert(stops == 1 && !pumps);
    ++statuses;
    *value = {};
    value->running = scenario == 6;
    return scenario != 5;
}

bool pump(void *cookie) {
    assert(stops == 1 && statuses == 1);
    ++pumps;
    return scenario != 7 && static_cast<portaos::AppGui *>(cookie)->refresh();
}

}

extern "C" [[noreturn]] void hackrf_handoff() {
    assert(scenario == 8 && stops == 1 && statuses == 1 && pumps == 1);
    assert(root->first_child() == nullptr); // No GUI callback survives takeover.
    std::longjmp(returned, 1);
}

int main() {
    void *memory = mmap(reinterpret_cast<void *>(0x10000000), 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);

    assert(memory != MAP_FAILED);

    auto       *vectors = static_cast<uint32_t *>(memory);
    lacon::Font normal(portaos::jetbrains_16), small(portaos::jetbrains_12);

    assert(portaos::theme::init(normal, small));

    for (scenario = 0; scenario <= 8; ++scenario) {
        lacon::Object     screen;
        lacon::DrawBuffer buffer;
        uint8_t           pixels[240 * 8 * 2];
        Output            output;

        root = &screen;
        stops = statuses = pumps = 0;
        vectors[0] = 0x10087fe0;
        vectors[1] = 0x501;
        assert(screen.set_size(240, 320) && screen.add_style(portaos::theme::screen));
        assert(buffer.attach(pixels, sizeof(pixels), 240, 8, lacon::ColorFormat::RGB565));

        lacon::Display        display(screen, buffer, output, { 240, 320 });
        portaos::AppGui       gui(screen, display, pump);
        portaos::app::Context context {};

        context.abi = portaos::app::Abi;
        context.size = sizeof(context);
        context.gui = &gui.api();
        context.dsp_stop = stop;
        context.dsp_status = status;

        if (scenario == 1)
            vectors[0] = 0x20008000;
        else if (scenario == 2)
            vectors[1] &= ~1u;
        else if (scenario == 3)
            vectors[1] = 0x10001;

        if (!setjmp(returned)) {
            const int32_t result = app_entry(scenario ? &context : nullptr);
            const int32_t expected = !scenario ? -1 : scenario <= 3 ? -2
                                                  : scenario <= 6   ? -3
                                                                    : -4;

            assert(scenario != 8 && result == expected);
        } else {
            assert(scenario == 8);
        }

        if (scenario >= 7)
            assert(!screen.first_child());

        if (scenario <= 3)
            assert(!stops && !statuses && !pumps);
    }

    assert(munmap(memory, 4096) == 0);
}
