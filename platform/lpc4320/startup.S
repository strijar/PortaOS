.syntax unified
.cpu cortex-m4
.fpu fpv4-sp-d16
.thumb
.section .vectors,"a",%progbits
.balign 512
.word __stack_top
.word Reset_Handler
.rept 13
.word Fault_Handler
.endr
.word SysTick_Handler
.rept 64
.word Fault_Handler
.endr

.weak SysTick_Handler
.thumb_set SysTick_Handler, Fault_Handler

.section .text.Reset_Handler,"ax",%progbits
.global Reset_Handler
.type Reset_Handler,%function
.thumb_func
Reset_Handler:
    cpsid i
    ldr r0, =__stack_top
    msr msp, r0
    /* Hold M0APP reset; never write a zero to its RESET_CTRL1 bit. */
    ldr r0, =0x40053104
    mov r1, #0x01000000
    str r1, [r0]
    /* Explicit SRAM0 shadow mapping and vector table alias. */
    ldr r0, =0x40043100
    ldr r1, =0x10000000
    str r1, [r0]
    ldr r0, =0xe000ed08
    movs r1, #0
    str r1, [r0]
    /* Enable CP10/CP11 before entering hard-float C++. */
    ldr r0, =0xe000ed88
    ldr r1, [r0]
    orr r1, r1, #0x00f00000
    str r1, [r0]
    dsb
    isb
    ldr r0, =__data_load
    ldr r1, =__data_start
    ldr r2, =__data_end
1:  cmp r1, r2
    bcs 2f
    ldr r3, [r0], #4
    str r3, [r1], #4
    b 1b
2:  ldr r1, =__bss_start
    ldr r2, =__bss_end
    movs r3, #0
3:  cmp r1, r2
    bcs 4f
    str r3, [r1], #4
    b 3b
4:
#if PORTAOS_MEMORY_DIAGNOSTICS
    /* No stack users yet: paint the whole MSP reserve before C++/constructors. */
    ldr r1, =__stack_bottom
    ldr r2, =__stack_top
    ldr r3, =0xa5a5a5a5
6:  cmp r1, r2
    bcs 7f
    str r3, [r1], #4
    b 6b
7:
#endif
    bl runtime_start
    b Fault_Handler
.size Reset_Handler, .-Reset_Handler

.section .text.Fault_Handler,"ax",%progbits
.global Fault_Handler
.type Fault_Handler,%function
.thumb_func
Fault_Handler:
    cpsid i
    ldr r0, =portaos_status
    ldr r1, =0xf0000000
    mrs r2, ipsr
    orrs r1, r2
    str r1, [r0]
5:  wfi
    b 5b
.size Fault_Handler, .-Fault_Handler
