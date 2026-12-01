#include "controls.hpp"
#include "lcd.hpp"
#include "platform/lpc4320/interrupts.hpp"
#include "platform/lpc4320/platform.hpp"

namespace {

portaos::controls::Decoder decoder;

}

extern "C" void SysTick_Handler() {
    decoder.sample(portaos::lcd::read_controls());
}

namespace portaos::controls {

void start() noexcept {
    // Called once after LCD initialization/rendering, with PRIMASK still set.

    decoder.seed(lcd::read_controls());

    // Do not inherit enabled/pending external interrupts from ROM DFU.

    reg(0xe000e180) = 0xffffffff; // NVIC ICER0/1: 64 peripheral vector slots.
    reg(0xe000e184) = 0xffffffff;
    reg(0xe000e280) = 0xffffffff; // NVIC ICPR0/1.
    reg(0xe000e284) = 0xffffffff;

    reg(0xe000e010) = 0;
    reg(0xe000e014) = core_mhz * 1000 - 1; // 1 kHz at either supported M4 clock.
    reg(0xe000e018) = 0;
    reg(0xe000ed04) = (1u << 25) | (1u << 27); // ICSR PENDSTCLR | PENDSVCLR.
    reg(0xe000e010) = 7;                       // ENABLE | TICKINT | CLKSOURCE.

    asm volatile("dsb\n isb\n cpsie i" ::: "memory");
}

void discard() noexcept {
    InterruptGuard guard;

    decoder.discard(lcd::read_controls());
}

bool poll(Event &event) noexcept {
    InterruptGuard guard;

    return decoder.pop(event);
}

bool overflow() noexcept {
    InterruptGuard guard;

    return decoder.overflow();
}

}
