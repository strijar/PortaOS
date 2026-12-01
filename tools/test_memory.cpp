#include "platform/lpc4320/platform.hpp"
#include <cassert>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>

extern "C" {

alignas(8) char __heap_start[16384];
alignas(8) uint32_t __stack_bottom[2048];
asm(".global __heap_end\n.set __heap_end, __heap_start + 16384");
asm(".global __stack_top\n.set __stack_top, __stack_bottom + 8192");

void *_sbrk(ptrdiff_t increment);

int app_main() {
    return 0;
}

}

namespace portaos {

[[noreturn]] void stop(uint32_t) noexcept {
    std::abort();
}

}

int main() {
    uint32_t app_stack[16];

    portaos::stack_paint(app_stack, app_stack + 16);
    assert(portaos::stack_used(app_stack, app_stack + 16) == 0);
    app_stack[15] = 0;
    assert(portaos::stack_used(app_stack, app_stack + 16) == 4);
    app_stack[3] = 0;
    assert(portaos::stack_used(app_stack, app_stack + 16) == 52);
    app_stack[0] = 0;
    assert(portaos::stack_used(app_stack, app_stack + 16) == sizeof(app_stack));
    portaos::stack_paint(app_stack, app_stack + 16);
    assert(portaos::stack_used(app_stack, app_stack + 16) == 0);
    assert(portaos::stack_used(app_stack, app_stack) == 0);

    for (auto &word : __stack_bottom)
        word = 0xa5a5a5a5u;

    assert(portaos::stack_used_bytes() == 0);
    __stack_bottom[2047] = 0;
    assert(portaos::stack_used_bytes() == 4);
    __stack_bottom[1800] = 0;
    assert(portaos::stack_used_bytes() == 992);
    __stack_bottom[1800] = 0xa5a5a5a5u;
    assert(portaos::stack_used_bytes() == 992);
    __stack_bottom[0] = 0;
    assert(portaos::stack_used_bytes() == 8192);

    assert(portaos::heap_peak_bytes() == 0);
    assert(_sbrk(1024) == __heap_start);
    assert(portaos::heap_peak_bytes() == 1024);
    assert(_sbrk(-512) == __heap_start + 1024);
    assert(portaos::heap_peak_bytes() == 1024);
    assert(_sbrk(15872) == __heap_start + 512);
    assert(portaos::heap_peak_bytes() == 16384);
    assert(_sbrk(1) == reinterpret_cast<void *>(-1));
    assert(errno == ENOMEM);
    assert(_sbrk(std::numeric_limits<ptrdiff_t>::min()) == reinterpret_cast<void *>(-1));
    assert(_sbrk(0) == __heap_start + 16384);
    assert(_sbrk(-16384) == __heap_start + 16384);
    assert(_sbrk(-1) == reinterpret_cast<void *>(-1));
    assert(_sbrk(std::numeric_limits<ptrdiff_t>::max()) == reinterpret_cast<void *>(-1));
    assert(_sbrk(0) == __heap_start);
    assert(portaos::heap_peak_bytes() == 16384);
}
