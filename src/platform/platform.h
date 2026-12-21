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
/* Input for the given frame: buttons held down (AMIGA_BTN_* bits), how far
 * the mouse moved since the last frame (in mouse counts) and key events. */
#define PLAT_MAX_KEYS 32
typedef struct plat_input {
    unsigned buttons;
    int      mouse_dx, mouse_dy;
    /* Key events in order: Amiga raw code (0x00-0x67), | 0x80 on release. */
    uint8_t  keys[PLAT_MAX_KEYS];
    unsigned nkeys;
} plat_input_t;
void        plat_poll_input(uint32_t frame, plat_input_t *in);
/* The frame's sound: n stereo frames of interleaved signed 16-bit L, R
 * at 48 kHz (about 960 per frame). */
void        plat_audio(const int16_t *samples, uint32_t n);
__attribute__((noreturn)) void plat_halt(void);

#endif
