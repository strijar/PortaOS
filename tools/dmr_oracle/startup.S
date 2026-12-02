.syntax unified
.cpu cortex-m4
.thumb
.section .vectors,"a"
.word 0x20010000
.word Reset_Handler
.rept 12
.word Oracle_Fault_Handler
.endr
.word PendSV_Handler
#ifdef PORTAOS_ORACLE_PAYLOAD
.word Oracle_SysTick_Handler
.word Oracle_Fault_Handler
.word Oracle_M0APP_IRQHandler
#elif defined(PORTAOS_ORACLE_RX)
.word Oracle_Fault_Handler
.word Oracle_Fault_Handler
.word Oracle_Fault_Handler
.word Test_DMA_IRQHandler
#else
.word Oracle_Fault_Handler
#endif

.weak PendSV_Handler
.thumb_set PendSV_Handler, Oracle_Fault_Handler

.section .text.Reset_Handler,"ax"
.global Reset_Handler
.thumb_func
Reset_Handler:
    ldr r0, =0xe000ed88
    ldr r1, =0x00f00000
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
4:  bl main
5:  b 5b

.thumb_func
Oracle_Fault_Handler:
    b Oracle_Fault_Handler
