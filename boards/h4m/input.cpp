/*
    ChibiOS/RT - Copyright (C) 2006-2013 Giovanni Di Sirio
                 Copyright (C) 2014 Jared Boone, ShareBrained Technology

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
    See the License for the specific language governing permissions and
    limitations under the License.
*/
// RIT setup adapted for bare-metal 1 kHz input polling from Mayhem
// LPC43xx_M0/hal_lld.c, fd78b3b159f108d866931038dfdb2c6832ea447f.
// Local license copy: licenses/Apache-2.0.txt.
#include "controls.hpp"
#include "lcd.hpp"
#include "platform/lpc4320/interrupts.hpp"
#include "platform/lpc4320/platform.hpp"

namespace {

portaos::controls::Decoder decoder;

}

extern "C" void RITIMER_IRQHandler() {
    // M0 IRQ11 is shared with WWDT. Only a RIT match represents an input tick.
    if (!(portaos::reg(0x400c0008) & 1))
        return;

    portaos::reg(0x400c0008) = 15; // W1C RITINT; preserve auto-clear/debug/run.
    decoder.sample(portaos::lcd::read_controls());
}

namespace portaos::controls {

void start() noexcept {
    // Called once after LCD initialization/rendering, with PRIMASK still set.

    decoder.seed(lcd::read_controls());

    // Do not inherit enabled/pending external interrupts from ROM DFU.

    reg(0xe000e180) = 0xffffffff; // NVIC ICER0: 32 M0 peripheral vector slots.
    reg(0xe000e280) = 0xffffffff; // NVIC ICPR0.

    // LPC43xx M0 has no SysTick: use RIT, as Mayhem's M0 HAL does.
    // CCU1 CLK_M4_RITIMER is a shared branch of the 200 MHz core clock.
    reg(0x40051600) = 3; // RUN | AUTO.

    const uint32_t begin = cycle_count();

    while (!(reg(0x40051604) & 1))
        if (cycle_count() - begin > core_mhz * 10000)
            stop(0xe00b);

    reg(0x400c0008) = 7; // Clear pending match, stop, auto-clear and debug halt.
    reg(0x400c0004) = 0; // Exact match, no masked counter bits.
    reg(0x400c0000) = core_mhz * 1000 - 1;
    reg(0x400c000c) = 0;
    reg(0xe000e280) = 1u << 11;
    reg(0xe000e100) = 1u << 11; // M0 RITIMER_OR_WWDT IRQ.
    reg(0x400c0008) = 14;       // Enable 1 kHz sampling.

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
