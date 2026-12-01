/* Independent AAPCS/ARMv7-M bridge, not an RTOS context switch.
 * Local reference: ChibiOS ARMCMx chcore_v7m.c / crt0.c in Mayhem.
 * Enter/leave only from privileged Thread mode on MSP. App returns normally.
 * Never called from Handler mode; no active lazy exception frame at entry.
 */

.syntax unified
.cpu cortex-m4
.fpu fpv4-sp-d16
.thumb
.section .text.portaos_app_call,"ax",%progbits
.global portaos_app_call
.type portaos_app_call,%function
.thumb_func

portaos_app_call:
    /* r0 = Thumb entry, r1 = PSP top, r2 = Context pointer. */

    mrs r3, primask
    cpsid i
    push {r4-r11, lr}
    sub sp, sp, #4
    mrs r4, control
    mrs r5, psp
    mrs r6, basepri
    mrs r7, faultmask
    push {r3-r7}
    sub sp, sp, #4

    /* Enable automatic/lazy FP exception preservation; restore policy later.
     * FPCCR address/bits: local ChibiOS common/ARMCMx/nvic.h. */

    ldr r4, =0xe000ef34
    ldr r5, [r4]
    push {r4, r5}
    orr r6, r5, #0xc0000000
    str r6, [r4]
    dsb

    /* CONTROL was captured before these FP instructions set FPCA. */

    vpush {s16-s31}
    vmrs r4, fpscr
    push {r4, r5}

    /* 144-byte aligned MSP save frame remains untouched while app uses PSP. */

    msr psp, r1
    mov r12, r0
    mov r0, r2
    movs r2, #2
    msr control, r2
    dsb
    isb
    msr primask, r3
    blx r12

    /* No stack access until SP selection is restored. r0 is the result. */

    cpsid i
    movs r1, #0
    msr control, r1
    isb
    pop {r1, r2}
    vmsr fpscr, r1
    vpop {s16-s31}
    pop {r1, r2}
    str r2, [r1]
    dsb
    add sp, sp, #4
    pop {r3-r7}
    msr psp, r5
    msr basepri, r6
    msr faultmask, r7

    /* Last FP instruction is above: restore the original FPCA exactly. */

    msr control, r4
    isb
    add sp, sp, #4
    pop {r4-r11, lr}
    msr primask, r3
    bx lr
.size portaos_app_call, .-portaos_app_call
