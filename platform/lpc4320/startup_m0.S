.syntax unified
.cpu cortex-m0
.thumb
.section .vectors,"a",%progbits
.balign 512
.word __stack_top
.word Reset_Handler
.rept 13
.word Fault_Handler
.endr
.word Fault_Handler /* SysTick is not implemented on LPC43xx M0. */
.rept 11
.word Fault_Handler
.endr
.word RITIMER_IRQHandler /* External IRQ11, vector offset 0x6c. */
.rept 20
.word Fault_Handler
.endr
.section .text.Reset_Handler,"ax",%progbits
.global Reset_Handler
.type Reset_Handler,%function
.thumb_func
Reset_Handler:
    cpsid i
    movs r0, #6
    bl portaos_boot_trace
    ldr r0, =__data_load
    ldr r1, =__data_start
    ldr r2, =__data_end
1:  cmp r1, r2
    bcs 2f
    ldmia r0!, {r3}
    stmia r1!, {r3}
    b 1b
2:  ldr r1, =__bss_start
    ldr r2, =__bss_end
    movs r3, #0
3:  cmp r1, r2
    bcs 4f
    stmia r1!, {r3}
    b 3b
4:
#if PORTAOS_MEMORY_DIAGNOSTICS
    ldr r1, =__stack_bottom
    ldr r2, =__stack_top
    ldr r3, =0xa5a5a5a5
5:  cmp r1, r2
    bcs 6f
    stmia r1!, {r3}
    b 5b
6:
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
    movs r0, #9
    bl portaos_boot_error
7:  b 7b
.size Fault_Handler, .-Fault_Handler
