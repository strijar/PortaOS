#include "platform.hpp"
#include <cerrno>
#include <cstddef>
#include <sys/stat.h>

#if PORTAOS_MEMORY_DIAGNOSTICS

namespace {

uint32_t heap_peak = 0;

}

extern "C" uint32_t __stack_bottom[], __stack_top[];

namespace portaos {

void stack_paint(uint32_t *begin, uint32_t *end) noexcept {
    for (volatile uint32_t *p = begin; p != end; ++p)
        *p = 0xa5a5a5a5u;
}

uint32_t stack_used(const uint32_t *begin, const uint32_t *end) noexcept {
    const volatile uint32_t *p = begin;

    while (p != end && *p == 0xa5a5a5a5u)
        ++p;

    return (end - p) * sizeof(uint32_t);
}

uint32_t heap_peak_bytes() noexcept {
    return heap_peak;
}

uint32_t stack_used_bytes() noexcept {
    static uintptr_t lowest = reinterpret_cast<uintptr_t>(__stack_top);
    const uintptr_t  bottom = reinterpret_cast<uintptr_t>(__stack_bottom);
    uintptr_t        untouched = bottom;

    while (untouched < lowest && *reinterpret_cast<volatile uint32_t *>(untouched) == 0xa5a5a5a5u)
        untouched += sizeof(uint32_t);

    if (untouched < lowest)
        lowest = untouched;

    return reinterpret_cast<uintptr_t>(__stack_top) - lowest;
}

}

#endif

extern "C" {

extern char       __heap_start[], __heap_end[];
using Init = void (*)();
extern Init       __preinit_array_start[], __preinit_array_end[];
extern Init       __init_array_start[], __init_array_end[];
int               app_main();

[[noreturn]] void runtime_start() {
    for (Init *p = __preinit_array_start; p != __preinit_array_end; ++p)
        (*p)();

    for (Init *p = __init_array_start; p != __init_array_end; ++p)
        (*p)();

    portaos::stop(0xe0000000u | unsigned(app_main()));
}

void *_sbrk(ptrdiff_t increment) {
    static uintptr_t end = reinterpret_cast<uintptr_t>(__heap_start);
    const uintptr_t  lower = reinterpret_cast<uintptr_t>(__heap_start);
    const uintptr_t  upper = reinterpret_cast<uintptr_t>(__heap_end);

    if ((increment >= 0 && uintptr_t(increment) > upper - end) ||
        (increment < 0 && uintptr_t(-(increment + 1)) + 1 > end - lower)) {
        errno = ENOMEM;
        return reinterpret_cast<void *>(-1);
    }

    const uintptr_t previous = end;

    end += increment;

#if PORTAOS_MEMORY_DIAGNOSTICS
    if (end - lower > heap_peak)
        heap_peak = end - lower;
#endif

    return reinterpret_cast<void *>(previous);
}

int _write(int, const void *, size_t) {
    errno = ENOSYS;
    return -1;
}

int _read(int, void *, size_t) {
    errno = ENOSYS;
    return -1;
}

int _close(int) {
    errno = EBADF;
    return -1;
}

int _fstat(int, struct stat *) {
    errno = EBADF;
    return -1;
}

int _isatty(int) {
    errno = ENOTTY;
    return 0;
}

int _lseek(int, int, int) {
    errno = EBADF;
    return -1;
}

int _getpid() {
    errno = ENOSYS;
    return -1;
}

int _kill(int, int) {
    errno = ENOSYS;
    return -1;
}

[[noreturn]] void _exit(int) {
    portaos::stop(0xe0000001);
}

void __cxa_pure_virtual() {
    portaos::stop(0xe0000002);
}

void *__dso_handle = nullptr;
}
