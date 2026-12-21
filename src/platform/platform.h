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
/* An ADF for DF0 (ADF_SIZE bytes, writable memory), or NULL. */
uint8_t    *plat_adf(int *write_protected);
/* Called at the end if the emulated machine wrote to the disk. */
void        plat_adf_changed(const uint8_t *adf);
/* How long to run a ROM, in seconds of A1200 time; and the drive speed
 * multiplier (1 = real 300 rpm). */
int         plat_run_seconds(int suggested);
int         plat_disk_speed(void);
/* Called with each finished frame (DISPLAY_W x DISPLAY_H, 0x00RRGGBB);
 * frame counts from 1, and PLAT_LAST_FRAME marks the final call. */
#define PLAT_LAST_FRAME 0xFFFFFFFFu
void        plat_present(const uint32_t *fb, int w, int h, uint32_t frame);
/* Buttons held down at the start of the given frame (AMIGA_BTN_* bits). */
unsigned    plat_buttons(uint32_t frame);
__attribute__((noreturn)) void plat_halt(void);

#endif
