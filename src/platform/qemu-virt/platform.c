/*
 * platform.c - QEMU "virt" machine, for development without touching the
 * real hardware. PL011 UART at 0x09000000; PSCI over HVC to power off.
 */
#include "../platform.h"

#define PL011_BASE 0x09000000UL
#define PL011_DR   0x00
#define PL011_FR   0x18
#define FR_TXFF    (1u << 5)

void plat_init(void) {}

const char *plat_name(void) { return "QEMU virt (Cortex-A53)"; }

void plat_putc(char c)
{
    while (*(volatile unsigned *)(PL011_BASE + PL011_FR) & FR_TXFF) {}
    *(volatile unsigned *)(PL011_BASE + PL011_DR) = (unsigned char)c;
}

void plat_halt(void)
{
    register unsigned long x0 __asm__("x0") = 0x84000008UL;   /* PSCI SYSTEM_OFF */
    __asm__ volatile("hvc #0" : "+r"(x0));
    for (;;) __asm__ volatile("wfe");
}
