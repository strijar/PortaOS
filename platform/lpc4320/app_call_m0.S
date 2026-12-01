/* Privileged same-build M0 app; PSP for app and MSP for all exceptions.
 * Save 48 bytes on MSP. r4-r11 are preserved by the AAPCS app and bridge.
 * CONTROL/PSP/PRIMASK are restored explicitly before returning to C++. */
.syntax unified
.cpu cortex-m0
.thumb
.section .text.portaos_app_call,"ax",%progbits
.global portaos_app_call
.type portaos_app_call,%function
.thumb_func
portaos_app_call:
    push {r4-r7, lr}
    mov r4, r8
    mov r5, r9
    mov r6, r10
    mov r7, r11
    push {r4-r7}
    mrs r4, control
    mrs r5, psp
    mrs r6, primask
    push {r4-r6}
    mov r3, r0
    mov r0, r2
    msr psp, r1
    movs r4, #2
    msr control, r4
    isb
    blx r3
    /* No PSP access after the call. Exceptions still use saved MSP. */
    cpsid i
    movs r1, #0
    msr control, r1
    isb
    pop {r4-r6}
    msr psp, r5
    msr control, r4
    isb
    msr primask, r6
    pop {r4-r7}
    mov r8, r4
    mov r9, r5
    mov r10, r6
    mov r11, r7
    pop {r4-r7, pc}
.size portaos_app_call, .-portaos_app_call
