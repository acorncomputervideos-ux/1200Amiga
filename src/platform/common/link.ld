/* Shared AArch64 link map. Both the H6 and QEMU virt put DRAM at
 * 0x40000000; we load at the conventional arm64 kernel address. */
ENTRY(_start)

SECTIONS
{
    . = 0x40080000;
    __image_start = .;

    .text   : { KEEP(*(.text.boot)) *(.text .text.*) }
    .rodata : { *(.rodata .rodata.*) }
    .data   : { *(.data .data.*) }

    .bss (NOLOAD) : ALIGN(16) {
        __bss_start = .;
        *(.bss .bss.*) *(COMMON)
        . = ALIGN(16);
        __bss_end = .;
    }

    . = ALIGN(16);
    . += 0x10000;                     /* 64 KB boot stack */
    __stack_top = .;

    __image_size = __stack_top - __image_start;

    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
