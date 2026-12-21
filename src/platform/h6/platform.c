/*
 * platform.c - THEA1200 (Allwinner H6) platform layer.
 *
 * UART0 is a 16550-compatible port at 0x05000000 with 32-bit register
 * spacing. U-Boot has already set it to 115200 8N1 and muxed the pins,
 * so we only need to write to it.
 */
#include "../platform.h"

#define UART0_BASE 0x05000000UL
#define UART_THR   0x00
#define UART_LSR   0x14
#define LSR_THRE   (1u << 5)

static inline void mmio_write(unsigned long addr, unsigned v) { *(volatile unsigned *)addr = v; }
static inline unsigned mmio_read(unsigned long addr) { return *(volatile unsigned *)addr; }

void plat_init(void) {}

const char *plat_name(void) { return "THEA1200 (Allwinner H6)"; }

void plat_putc(char c)
{
    while (!(mmio_read(UART0_BASE + UART_LSR) & LSR_THRE)) {}
    mmio_write(UART0_BASE + UART_THR, (unsigned char)c);
}

void plat_halt(void)
{
    for (;;) __asm__ volatile("wfe");
}
