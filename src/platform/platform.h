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
/* Optional 512 KB extended ROM (AROS needs one), or NULL. */
const uint8_t *plat_ext_rom(size_t *size);
/* Called with each finished frame (DISPLAY_W x DISPLAY_H, 0x00RRGGBB). */
void        plat_present(const uint32_t *fb, int w, int h);
__attribute__((noreturn)) void plat_halt(void);

#endif
