#include "system/app_abi.hpp"

using Init = void (*)();
extern "C" Init __init_array_start[], __init_array_end[], __fini_array_start[], __fini_array_end[];

namespace {

volatile uint32_t initialized = 0x13579bdf;
volatile uint32_t constructed;
volatile uint32_t destroyed;
volatile uint32_t local_destroyed;

struct Initialize {
    Initialize() {
        constructed = 7;
    }
};

Initialize initialize;

struct Local {
    ~Local() {
        local_destroyed = 11;
    }
};

__attribute__((destructor)) void finish() {
    destroyed = 13;
}

}

// Loader already copied data and zeroed BSS. This entry is the app startup;
// it owns initialization and cleanup before returning to the kernel.

extern "C" int32_t app_entry(const portaos::app::Context *context) {
    uint32_t control, psp, msp;

    asm volatile("mrs %0, control\n mrs %1, psp\n mrs %2, msp" : "=r"(control), "=r"(psp), "=r"(msp));

    if (!context || context->abi != portaos::app::Abi || context->size != sizeof(*context))
        return -1;

    if ((control & 3) != 2 || (psp & 7) || psp < context->stack_begin || psp >= context->stack_end ||
        msp < 0x20006000 || msp > 0x20008000)
        return -2;

    if (initialized != 0x13579bdf || constructed || destroyed || local_destroyed)
        return -3;

    for (Init *p = __init_array_start; p != __init_array_end; ++p)
        (*p)();

    {
        Local          local;
        volatile float a = 1.5f, b = 2.0f;
        volatile float product = a * b;

        if (product != 3.0f)
            return -4;
    }

    for (Init *p = __fini_array_end; p != __fini_array_start;)
        (*--p)();

    if (constructed != 7 || destroyed != 13 || local_destroyed != 11)
        return -5;

    return 42;
}
