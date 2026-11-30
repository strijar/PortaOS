#include "platform.hpp"
#include <cerrno>
#include <cstddef>
#include <sys/stat.h>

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
