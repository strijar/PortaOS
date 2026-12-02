/* Derived from Mayhem application/core_control.cpp.
 * Copyright (C) 2015 Jared Boone, ShareBrained Technology, Inc.
 * Copyright (C) 2023 Bernd Herzog
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */

/* One-way M0 handoff, following Mayhem application/core_control.cpp:
 * m4_init_prepared(..., true), then m0_halt().
 * Registers: pinned libopencm3 lpc43xx/{memorymap,creg,rgu}.h.
 * This entire sequence and its literals live in the app's AHB1 RAM.
 * Do not call Flash or touch the stack after PERIPH_RST: HackRF disables
 * SPIFI and reuses both PortaOS cores and all AHB banks.
 */
.syntax unified
.cpu cortex-m0
.thumb
.section .text.hackrf_handoff,"ax",%progbits
.global hackrf_handoff
.type hackrf_handoff,%function
.thumb_func
hackrf_handoff:
    cpsid i
    /* Mayhem shutdown_base_12mhz / set_idivc_base_clocks.
     * HackRF shuts down Si5351 before setting up its XTAL/PLL1. PortaOS's
     * PLL1 uses Si5351 GP_CLKIN, so no live consumer may depend on it here.
     * Switch SPIFI first while parked M4 is still executing resident Flash.
     */
    ldr r0, =0x40050064          /* CGU_BASE_PERIPH_CLK */
    ldr r1, =0x01000800          /* IRC, AUTOBLOCK, enabled */
    str r1, [r0, #12]           /* SPIFI */
    dsb
    isb
    str r1, [r0, #8]            /* M4 and M0 core clock */
    str r1, [r0, #0]            /* PERIPH */
    str r1, [r0, #28]           /* APB1 / I2C0 */
    str r1, [r0, #32]           /* APB3 */
    str r1, [r0, #44]           /* SDIO */
    str r1, [r0, #48]           /* SSP0 */
    str r1, [r0, #52]           /* SSP1 */
    dsb
    isb
    ldr r0, =0x40043100          /* CREG_M4MEMMAP */
    ldr r1, =0x10000000          /* Loaded HackRF RAM image, shadowed at 0 */
    str r1, [r0]
    dsb
    isb
    ldr r0, =0x40053100          /* RGU_RESET_CTRL0 */
    movs r1, #2                 /* PERIPH_RST (also resets M4) */
    ldr r2, =0x40053104          /* RGU_RESET_CTRL1 */
    movs r3, #1
    lsls r3, r3, #24            /* M0APP_RST */
    str r1, [r0]
    dsb
    str r3, [r2]
    dsb
1:  wfi
    b 1b
.ltorg
.size hackrf_handoff, .-hackrf_handoff
.section .note.GNU-stack,"",%progbits
