/* Fixed 4096-byte RX snapshot copy; resident ETB code, independent of app RAM. */
.syntax unified
.cpu cortex-m4
.thumb
.section .rx_copy,"ax",%progbits
.balign 4
.global portaos_rx_copy
.type portaos_rx_copy,%function
.thumb_func

portaos_rx_copy:
    /* r0 = word-aligned snapshot, r1 = word-aligned DMA source.
     * IRQs remain enabled; the caller rejects a concurrently overwritten block. */
    push {r4-r6, lr}
    movw r2, #256
1:  ldmia r1!, {r3-r6}
    stmia r0!, {r3-r6}
    subs r2, #1
    bne 1b
    pop {r4-r6, pc}
.size portaos_rx_copy, .-portaos_rx_copy
