/*
 * start.S - AArch64 entry point, shared by the H6 and QEMU builds.
 *
 * The image starts with a standard arm64 Linux "Image" header, so U-Boot can
 * start it with either `booti` or `go`. Only CPU 0 runs; the others stay
 * parked by ATF/PSCI.
 *
 * We always continue at EL1:
 *  - booti (and QEMU) enter with the MMU and caches off.
 *  - `go` enters at EL2 with U-Boot's MMU and caches still on, so we first
 *    clean our image and the Kickstart out of the data cache to RAM, then
 *    turn the EL2 MMU off before dropping to EL1.
 */
#define ROM_LOAD_ADDR 0x48000000
#define ROM_LOAD_END  0x48300000              /* Kickstart, extended ROM, ADF */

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
    mov     x19, x0                 /* save DTB pointer (0 under U-Boot `go`) */
    mrs     x1, mpidr_el1
    and     x1, x1, #0xff
    cbnz    x1, park                /* secondary core: sleep              */

    mrs     x0, CurrentEL
    lsr     x0, x0, #2
    cmp     x0, #2
    b.ne    at_el1

    /* ---- EL2 -------------------------------------------------------- */
    mrs     x1, sctlr_el2
    tst     x1, #(1 << 2)           /* data cache on? (U-Boot `go`)        */
    b.eq    1f
    ldr     x0, =__image_start
    ldr     x2, =__stack_top
    bl      clean_dcache_range
    ldr     x0, =ROM_LOAD_ADDR
    ldr     x2, =ROM_LOAD_END
    bl      clean_dcache_range
1:  mrs     x1, sctlr_el2
    bic     x1, x1, #(1 << 0)       /* M: MMU off                          */
    bic     x1, x1, #(1 << 2)       /* C: data cache off                   */
    bic     x1, x1, #(1 << 12)      /* I: instruction cache off            */
    msr     sctlr_el2, x1
    isb
    ic      iallu
    dsb     sy
    isb

    mov     x1, #(1 << 31)          /* HCR_EL2.RW: EL1 runs AArch64        */
    msr     hcr_el2, x1
    mov     x1, #3                  /* EL1 may use the physical timer      */
    msr     cnthctl_el2, x1
    msr     cntvoff_el2, xzr
    mov     x1, #0x33ff             /* CPTR_EL2: no FP/SIMD traps          */
    msr     cptr_el2, x1
    ldr     x1, =0x30d00800         /* SCTLR_EL1: RES1 bits, MMU off       */
    msr     sctlr_el1, x1
    mov     x1, #0x3c5              /* EL1h with DAIF masked               */
    msr     spsr_el2, x1
    adr     x1, at_el1
    msr     elr_el2, x1
    eret

    /* ---- EL1 -------------------------------------------------------- */
at_el1:
    mov     x1, #(3 << 20)          /* CPACR_EL1.FPEN: allow FP/SIMD       */
    msr     cpacr_el1, x1
    isb

    ldr     x0, =__stack_top
    mov     sp, x0

    ldr     x0, =__bss_start        /* clear BSS                           */
    ldr     x1, =__bss_end
2:  cmp     x0, x1
    b.hs    3f
    str     xzr, [x0], #8
    b       2b

3:  bl      mmu_init                /* identity map, caches on             */
    ldr     x0, =boot_dtb           /* publish the DTB pointer to C         */
    str     x19, [x0]               /* (x19 is callee-saved across mmu_init) */
    bl      kernel_main
park:
    wfe
    b       park

/* Clean and invalidate [x0, x2) to the point of coherency. Uses x3-x5. */
clean_dcache_range:
    mrs     x3, ctr_el0
    ubfx    x3, x3, #16, #4         /* DminLine: log2(words)               */
    mov     x4, #4
    lsl     x4, x4, x3              /* line size in bytes                  */
    sub     x5, x4, #1
    bic     x0, x0, x5
4:  dc      civac, x0
    add     x0, x0, x4
    cmp     x0, x2
    b.lo    4b
    dsb     sy
    ret
