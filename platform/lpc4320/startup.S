.syntax unified
.cpu cortex-m4
.fpu fpv4-sp-d16
.thumb
.section .vectors,"a",%progbits
.balign 512
#if PORTAOS_XIP_AHB_DATA
.word __boot_stack_top
#else
.word __stack_top
#endif
.word Reset_Handler
.rept 12
.word Fault_Handler
.endr
.word PendSV_Handler
.word SysTick_Handler
.word Fault_Handler
.word M0APP_IRQHandler
.word DMA_IRQHandler
.rept 61
.word Fault_Handler
.endr

.weak PendSV_Handler
.thumb_set PendSV_Handler, Fault_Handler

.weak DMA_IRQHandler
.thumb_set DMA_IRQHandler, Fault_Handler

.weak M0APP_IRQHandler
.thumb_set M0APP_IRQHandler, Fault_Handler

.weak SysTick_Handler
.thumb_set SysTick_Handler, Fault_Handler

.section .text.Reset_Handler,"ax",%progbits
.global Reset_Handler
.type Reset_Handler,%function
.thumb_func
Reset_Handler:
    cpsid i
#if PORTAOS_XIP_AHB_DATA
    ldr r0, =__boot_stack_top
#else
    ldr r0, =__stack_top
#endif
    msr msp, r0
    /* Shared peripheral bus must not depend on the removed LED stage probe.
     * Local libopencm3 LPC43xx ccu.h: CLK_M4_BUS.RUN. */
    ldr r0, =0x40051400
    ldr r1, [r0]
    orr r1, r1, #1
    str r1, [r0]
    dsb
    /* Hold M0APP reset; never write a zero to its RESET_CTRL1 bit. */
    ldr r0, =0x40053104
    mov r1, #0x01000000
    str r1, [r0]
    /* Linker-selected shadow mapping and vector table (SRAM or SPIFI XIP). */
    ldr r0, =0x40043100
#if PORTAOS_XIP
    ldr r1, =__shadow_base
#else
    ldr r1, =0x10000000
#endif
    str r1, [r0]
    ldr r0, =0xe000ed08
#if PORTAOS_XIP
    ldr r1, =__vector_base
#else
    movs r1, #0
#endif
    str r1, [r0]
    /* Enable CP10/CP11 before entering hard-float C++. */
    ldr r0, =0xe000ed88
    ldr r1, [r0]
    orr r1, r1, #0x00f00000
    str r1, [r0]
    dsb
    isb
#if PORTAOS_XIP_AHB_DATA
    /* Result and C++ probe stack stay in SRAM1 until AHB is validated. */
    sub sp, sp, #16
    mov r0, sp
    bl portaos_ram_probe
    cmp r0, #0
    beq Ram_Probe_Failed
#endif
.global __kernel_data_init
__kernel_data_init:
    ldr r0, =__data_load
    ldr r1, =__data_start
    ldr r2, =__data_end
1:  cmp r1, r2
    bcs 2f
    ldr r3, [r0], #4
    str r3, [r1], #4
    b 1b
2:  ldr r0, =__rx_copy_load
    ldr r1, =__rx_copy_start
    ldr r2, =__rx_copy_end
10: cmp r1, r2
    bcs 11f
    ldr r3, [r0], #4
    str r3, [r1], #4
    b 10b
11: dsb
    isb
    ldr r1, =__bss_start
    ldr r2, =__bss_end
    movs r3, #0
3:  cmp r1, r2
    bcs 4f
    str r3, [r1], #4
    b 3b
4:
#if PORTAOS_XIP_AHB_DATA
    /* Copy the result after bss clear, then abandon the temporary boot stack. */
    ldmia sp!, {r4-r7}
    ldr r0, =ram_probe
    stmia r0, {r4-r7}
    ldr r0, =__stack_top
    msr msp, r0
    dsb
    isb
#endif
.global __kernel_stack_ready
__kernel_stack_ready:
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
#if PORTAOS_XIP && (PORTAOS_XIP_FAST_SPIFI || PORTAOS_XIP_CACHE_DIAGNOSTICS || PORTAOS_XIP_RAM_HOT_CODE)
    ldr r0, =__ramfunc_load
    ldr r1, =__ramfunc_start
    ldr r2, =__ramfunc_end
8:  cmp r1, r2
    bcs 9f
    ldr r3, [r0], #4
    str r3, [r1], #4
    b 8b
9:  dsb
    isb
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
    tst lr, #4
    ite eq
    mrseq r0, msp
    mrsne r0, psp
    mov r1, lr
    mrs r2, ipsr
    /* Use the opposite bank: do not overwrite the captured exception frame. */
    tst lr, #4
    ite eq
    ldreq r3, =__boot_stack_top
    ldrne r3, =__stack_top
    msr msp, r3
    bl portaos_m4_fault
#if PORTAOS_XIP_AHB_DATA
    /* Exception during the early probe must not write unvalidated AHB bss. */
    mrs r0, msp
    ldr r1, =__boot_stack_top
    cmp r0, r1
    bls Early_Fault_Handler
#endif
    ldr r0, =portaos_status
    ldr r1, =0xf0000000
    mrs r2, ipsr
    orrs r1, r2
    str r1, [r0]
5:  wfi
    b 5b
.size Fault_Handler, .-Fault_Handler

#if PORTAOS_XIP_AHB_DATA
/* Early AHB failure: do not touch global data in an unvalidated bank. */
.section .text.Early_Fault_Handler,"ax",%progbits
.global Early_Fault_Handler
.type Early_Fault_Handler,%function
.thumb_func
Early_Fault_Handler:
    cpsid i
10: wfi
    b 10b
.size Early_Fault_Handler, .-Early_Fault_Handler
#endif

/* DEBUG-boot-stage: RAM probe returned false; keep its result in SRAM1. */
.section .text.Ram_Probe_Failed,"ax",%progbits
.type Ram_Probe_Failed,%function
.thumb_func
Ram_Probe_Failed:
    movs r0, #1
    bl portaos_boot_error
.size Ram_Probe_Failed, .-Ram_Probe_Failed
