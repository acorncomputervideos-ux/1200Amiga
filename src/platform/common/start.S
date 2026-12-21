/*
 * start.S - AArch64 entry point, shared by the H6 and QEMU builds.
 *
 * The image starts with a standard arm64 Linux "Image" header, so U-Boot can
 * start it with either `go 0x40080000` or `booti 0x40080000 - <fdt>`.
 * Only CPU 0 runs; the others are left parked (U-Boot and ATF already hold
 * them in PSCI off state on the H6).
 */
    .section .text.boot, "ax"
    .global _start
_start:
    b       real_start              /* code0                              */
    .long   0                       /* code1                              */
    .quad   0x80000                 /* text_offset from 2 MB-aligned base */
    .quad   __image_size            /* effective image size incl. BSS     */
    .quad   0x2                     /* flags: little-endian, 4 KB pages   */
    .quad   0, 0, 0                 /* reserved                           */
    .ascii  "ARM\x64"               /* magic                              */
    .long   0                       /* no PE header                       */

real_start:
    mrs     x1, mpidr_el1
    and     x1, x1, #0xff
    cbnz    x1, park                /* secondary core: sleep              */

    /* Allow FP/SIMD so the compiler (and later the JIT) can use NEON.    */
    mrs     x0, CurrentEL
    lsr     x0, x0, #2
    cmp     x0, #2
    b.ne    1f
    mrs     x1, cptr_el2            /* at EL2: clear CPTR_EL2.TFP         */
    bic     x1, x1, #(1 << 10)
    msr     cptr_el2, x1
1:  mov     x1, #(3 << 20)          /* CPACR_EL1.FPEN = 0b11              */
    msr     cpacr_el1, x1
    isb

    ldr     x0, =__stack_top
    mov     sp, x0

    ldr     x0, =__bss_start        /* clear BSS                          */
    ldr     x1, =__bss_end
2:  cmp     x0, x1
    b.hs    3f
    str     xzr, [x0], #8
    b       2b

3:  bl      kernel_main
park:
    wfe
    b       park
