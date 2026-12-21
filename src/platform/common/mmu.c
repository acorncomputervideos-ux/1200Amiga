/*
 * mmu.c - identity-mapped MMU with caches on, for the AArch64 targets.
 *
 * Without the MMU every access is treated as Device memory: uncached and
 * strictly aligned. That makes the emulator many times slower, and it would
 * stop the cores sharing memory coherently.
 *
 *   0x00000000 - 0x3FFFFFFF  Device-nGnRnE, never executable (all H6 and
 *                            QEMU virt peripherals live here)
 *   0x40000000 - 0x5FFFFFFF  Normal write-back cacheable, inner shareable
 *                            (the 512 MB of DRAM)
 *   everything else          unmapped
 *
 * 4 KB granule, 39-bit VA: a level-1 table of 1 GB entries, with the DRAM
 * gigabyte split into 2 MB blocks so nothing past 512 MB is mapped.
 *
 * Built with -mstrict-align: this runs before the MMU is on.
 */
#include <stdint.h>

#define DRAM_BASE  0x40000000UL
#define DRAM_SIZE  (512UL << 20)
#define BLOCK_2M   (2UL << 20)

#define PTE_VALID      (1UL << 0)
#define PTE_TABLE      (1UL << 1)    /* in L1: next level is a table      */
#define PTE_ATTR(i)    ((uint64_t)(i) << 2)
#define PTE_SH_INNER   (3UL << 8)
#define PTE_AF         (1UL << 10)
#define PTE_PXN        (1UL << 53)
#define PTE_UXN        (1UL << 54)

#define ATTR_DEVICE 0                /* MAIR index 0: Device-nGnRnE       */
#define ATTR_NORMAL 1                /* MAIR index 1: Normal WB RA WA     */
#define MAIR_VALUE  (0x00UL << (8 * ATTR_DEVICE) | 0xFFUL << (8 * ATTR_NORMAL))

#define TCR_T0SZ(n)   ((uint64_t)(n))
#define TCR_IRGN0_WB  (1UL << 8)
#define TCR_ORGN0_WB  (1UL << 10)
#define TCR_SH0_INNER (3UL << 12)
#define TCR_EPD1      (1UL << 23)    /* no TTBR1 walks                    */
#define TCR_IPS_36    (1UL << 32)

#define SCTLR_M (1UL << 0)
#define SCTLR_A (1UL << 1)
#define SCTLR_C (1UL << 2)
#define SCTLR_I (1UL << 12)

static uint64_t l1[512] __attribute__((aligned(4096)));
static uint64_t l2_dram[512] __attribute__((aligned(4096)));

void mmu_init(void)
{
    l1[0] = 0x00000000UL | PTE_VALID | PTE_ATTR(ATTR_DEVICE) | PTE_AF | PTE_PXN | PTE_UXN;
    l1[1] = (uint64_t)(uintptr_t)l2_dram | PTE_VALID | PTE_TABLE;
    for (unsigned i = 0; i < DRAM_SIZE / BLOCK_2M; i++)
        l2_dram[i] = (DRAM_BASE + i * BLOCK_2M) | PTE_VALID |
                     PTE_ATTR(ATTR_NORMAL) | PTE_SH_INNER | PTE_AF;

    uint64_t tcr = TCR_T0SZ(25) | TCR_IRGN0_WB | TCR_ORGN0_WB | TCR_SH0_INNER |
                   TCR_EPD1 | TCR_IPS_36;
    __asm__ volatile(
        "dsb  ish\n"
        "msr  mair_el1, %0\n"
        "msr  tcr_el1, %1\n"
        "msr  ttbr0_el1, %2\n"
        "isb\n"
        "tlbi vmalle1\n"
        "ic   iallu\n"
        "dsb  ish\n"
        "isb\n"
        :: "r"(MAIR_VALUE), "r"(tcr), "r"((uint64_t)(uintptr_t)l1) : "memory");

    uint64_t sctlr;
    __asm__ volatile("mrs %0, sctlr_el1" : "=r"(sctlr));
    sctlr |= SCTLR_M | SCTLR_C | SCTLR_I;
    sctlr &= ~SCTLR_A;
    __asm__ volatile("msr sctlr_el1, %0\n isb" :: "r"(sctlr) : "memory");
}

int mmu_enabled(void)
{
    uint64_t sctlr;
    __asm__ volatile("mrs %0, sctlr_el1" : "=r"(sctlr));
    return (sctlr & (SCTLR_M | SCTLR_C)) == (SCTLR_M | SCTLR_C);
}
