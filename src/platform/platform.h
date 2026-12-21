/*
 * platform.h - what the emulator needs from the machine it runs on.
 * Implementations: platform/h6 (THEA1200), platform/qemu-virt (development),
 * platform/host (Linux, for tests).
 */
#ifndef PLATFORM_H
#define PLATFORM_H

#include <stddef.h>
#include <stdint.h>

void        plat_init(void);
const char *plat_name(void);
void        plat_putc(char c);
uint64_t    plat_ticks(void);        /* free-running counter */
uint64_t    plat_tick_hz(void);
/* Kickstart image placed in memory by the loader (U-Boot, QEMU or a file). */
const uint8_t *plat_rom(size_t *size);
__attribute__((noreturn)) void plat_halt(void);

#endif
