ENTRY(Reset_Handler)
MEMORY {
    ROM (rx) : ORIGIN = 0, LENGTH = 256K
    RAM (rwx) : ORIGIN = 0x20000000, LENGTH = 64K
}
SECTIONS {
    .vectors : { KEEP(*(.vectors)) } > ROM
    .text : { *(.text*) *(.rodata*) } > ROM
    .ARM.exidx : { *(.ARM.exidx*) } > ROM
    .data : ALIGN(4) { __data_start = .; *(.data*) . = ALIGN(4); __data_end = .; } > RAM AT > ROM
    __data_load = LOADADDR(.data);
    .rx_copy : ALIGN(4) {
        __rx_copy_start = .; *(.rx_copy) . = ALIGN(4); __rx_copy_end = .;
    } > RAM AT > ROM
    __rx_copy_load = LOADADDR(.rx_copy);
    .bss (NOLOAD) : ALIGN(4) { __bss_start = .; *(.bss*) *(COMMON) . = ALIGN(4); __bss_end = .; } > RAM
    /DISCARD/ : { *(.comment) *(.note*) }
}
ASSERT(__bss_end <= 0x2000c000, "Oracle stack reserve")
