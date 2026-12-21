/* h6_start.h - the THEA1200's part of the first instructions in start.c, in
 * place of pi500_start.h (docs/THEA1200.md).
 *
 * The H6's firmware enters the kernel at EL1, not at EL2 as on a Pi, with MMU
 * and caches off. Cores 1 to 3 come from PSCI, at EL1 as well.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef H6_START_H
#define H6_START_H
#include "pi500.h"

#define TCR_INIT "0x2b5193519"

/* loaded at RAM + 0x80000, which is ours until the kernel moves away */
#define PI500_RELOCATE

/* SCTLR_EL1: reserved ones, C and I, EE and E0E (big endian). The constant
   pools below are big endian, so the ISB has to come before the next one. */
#define H6_SCTLR \
"       mov     x10, #0x1804        \n" \
"       movk    x10, #0x33d0, lsl #16 \n" \
"       msr     SCTLR_EL1, x10      \n" \
"       isb                         \n" \
"       tlbi    vmalle1             \n" \
"       ic      iallu               \n" \
"       dsb     nsh                 \n" \
"       isb                         \n"

/* only if some other loader enters at EL2 */
#define PI500_EL2 \
"       msr     CNTVOFF_EL2, xzr    \n" \
"       mov     x10, #0x33ff        \n" \
"       msr     CPTR_EL2, x10       \n" \
"       msr     HSTR_EL2, xzr       \n" \
H6_SCTLR

/* The map of all physical memory at 0xffffff9000000000: the first gigabyte is
   boot ROM and devices, not RAM. It must not be cached, or the processor reads
   ahead into device registers. x16 is mmu_kernel_L1. */
#define PI500_MAP_IO
#define PI500_PROTECT \
"       mov     x18, #" xstr(MMU_ISHARE|MMU_ACCESS|MMU_ATTR_DEVICE|MMU_PAGE) "\n" \
"       str     x18, [x16, #64 * 8] \n"

#define PI500_MMU_READY \
"       dsb     sy                  \n" \
"       ldr     x10, =h6_vectors    \n" \
"       msr     VBAR_EL1, x10       \n"

/* Cores 1 to 3 at EL1. Their physical address is not mapped once boot() has
   cleared the first map, so the fetch after "MMU on" faults: the vector for
   that fault is the way into the kernel's addresses. */
#define H6_SECONDARY \
H6_SCTLR \
"       mov     x10, #0x00300000    \n" \
"       msr     CPACR_EL1, x10      \n" \
"       ldr     x10, =" xstr(MMU_ATTR_ENTRIES) "\n" \
"       msr     MAIR_EL1, x10       \n" \
"       ldr     x10, =" TCR_INIT "  \n" \
"       msr     TCR_EL1, x10        \n" \
"       adrp    x10, mmu_user_L1    \n" \
"       msr     TTBR0_EL1, x10      \n" \
"       adrp    x10, mmu_kernel_L1  \n" \
"       msr     TTBR1_EL1, x10      \n" \
"       ldr     x10, =h6_sec_vectors \n" \
"       msr     VBAR_EL1, x10       \n" \
"       ldr     x11, =_sec_continue_boot \n" \
"       dsb     sy                  \n" \
"       isb                         \n" \
"       mrs     x10, SCTLR_EL1      \n" \
"       orr     x10, x10, #1        \n" \
"       msr     SCTLR_EL1, x10      \n" \
"       isb                         \n" \
"       br      x11                 \n"
#endif
