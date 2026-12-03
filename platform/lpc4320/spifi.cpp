/* Adapted from Mayhem board.cpp configure_spifi/pins_setup_spifi,
 * commit fd78b3b159f108d866931038dfdb2c6832ea447f.
 * ChibiOS/RT - Copyright (C) 2006-2013 Giovanni Di Sirio
 *              Copyright (C) 2014 Jared Boone, ShareBrained Technology
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *     http://www.apache.org/licenses/LICENSE-2.0
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License. Full text: licenses/Apache-2.0.txt.
 *
 * PortaOS changes: standalone SRAM routine, direct volatile MMIO, readback.
 * No SPIFI reset, command-mode transition, Flash erase or program operation.
 */

#include <cstdint>

// Called with IRQs disabled, after startup copies .ramfunc. This routine and
// its literal pool must stay in SRAM: do not call Flash-resident helpers here.

extern "C" __attribute__((section(".ramfunc"), noinline)) bool portaos_spifi_fast() noexcept {
    auto *const        scu = reinterpret_cast<volatile uint32_t *>(0x40086180);
    auto              &control = *reinterpret_cast<volatile uint32_t *>(0x40003000);
    auto              &divider = *reinterpret_cast<volatile uint32_t *>(0x4005004c);
    constexpr uint32_t control_value = 0x6001ffff;
    constexpr uint32_t divider_value = (9u << 24) | (1u << 11) | (2u << 2);

    asm volatile("dsb\n isb" ::: "memory");

    // SCU P3_3..P3_8: function 3, no pulls, fast slew, input and feedback enabled.

    for (unsigned pin = 3; pin <= 8; ++pin)
        scu[pin] = 0xf3;

    // Long idle timeout, prefetch enabled, falling-edge sampling with feedback.

    control = control_value;
    asm volatile("dsb" ::: "memory");

    // PLL1 remains at 288 MHz; change only the SPIFI divider from /9 to /3.

    divider = divider_value;
    asm volatile("dsb\n isb" ::: "memory");

    return control == control_value && divider == divider_value;
}
