/*
 * amiga.h - top-level A1200 machine state.
 *
 * The core is pure, freestanding C: it never touches host hardware, so the
 * same code runs bare-metal on THEA1200's Allwinner H6 and in host-side tests.
 */
#ifndef AMIGA_H
#define AMIGA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "audio.h"
#include "cia.h"
#include "custom.h"
#include "disk.h"
#include "floppy.h"
#include "gayle.h"
#include "keyboard.h"

#define CHIP_RAM_SIZE   (2u * 1024u * 1024u)   /* A1200: 2 MB chip RAM      */
#define ROM_BASE        0xF80000u              /* Kickstart at $F80000      */
#define EXT_ROM_BASE    0xE00000u              /* extended ROM (optional)   */
#define ROM_SIZE_MAX    (512u * 1024u)
#define ADDR_MASK       0x00FFFFFFu            /* 68EC020: 24-bit addresses */

/* PAL timing. The A1200's 68EC020 runs at 2x the colour clock. */
#define PAL_CPU_HZ          14187580u
#define PAL_ECLOCK_HZ       709379u
#define PAL_LINES_PER_FRAME 313u
#define PAL_CCKS_PER_LINE   227u               /* colour clocks per line    */
#define CPU_CYCLES_PER_CCK  4u                 /* 14 MHz CPU cycles / CCK   */

/* Framebuffer geometry (hires pixels x PAL lines, 0x00RRGGBB). */
#define DISPLAY_W   736
#define DISPLAY_H   286
#define DISPLAY_X0  0x58      /* lores beam position of the left edge */
#define DISPLAY_Y0  26        /* first beam line shown                */

typedef struct amiga {
    uint8_t       *chip_ram;          /* CHIP_RAM_SIZE bytes                */
    const uint8_t *rom;               /* Kickstart image (big-endian)      */
    uint32_t       rom_size;          /* 256 KB or 512 KB                  */
    const uint8_t *ext_rom;           /* optional 512 KB extended ROM at   */
    uint32_t       ext_rom_size;      /* $E00000 (as UAE; AROS needs it)   */

    custom_t custom;                  /* Alice / Lisa / Paula registers    */
    cia_t    cia_a;                   /* $BFE001, odd bytes, INT2          */
    cia_t    cia_b;                   /* $BFD000, even bytes, INT6         */
    gayle_t  gayle;
    floppy_t df0;
    disk_t   disk;
    audio_t  audio;                   /* Paula's four channels and the mix */
    keyboard_t kbd;                   /* on CIA-A's serial port            */

    uint32_t      *framebuffer;       /* DISPLAY_W x DISPLAY_H, or NULL    */

    uint64_t cpu_cycles;              /* total CPU cycles emulated         */
    int32_t  cpu_carry;               /* cycles the CPU overran last line  */
    int32_t  line_cycles;             /* CPU cycles done this line, before */
    bool     in_cpu;                  /* the current cpu_execute call      */
    int      irq_level;               /* level currently on the IPL pins   */
    bool     cpu_enabled;             /* false: chipset runs on its own    */
    uint32_t eclock_accum;            /* CPU cycles not yet turned to E    */
    uint32_t unmapped_reads, unmapped_writes;
    uint32_t last_unmapped;           /* address of the latest one         */
    uint8_t  buttons;                 /* AMIGA_BTN_* currently held down   */
} amiga_t;

/* Buttons, as the platform reports them (1 = pressed). */
#define AMIGA_BTN_LMB    0x01u        /* port 1 left mouse:  CIA-A PA6     */
#define AMIGA_BTN_RMB    0x02u        /* port 1 right mouse: POTGOR bit 10 */
#define AMIGA_BTN_FIRE2  0x04u        /* port 2 joystick fire: CIA-A PA7   */

/* Wire up the machine (chip_ram must point to CHIP_RAM_SIZE bytes) and
 * reset the chips. The CPU stays off until amiga_start_cpu(). */
void amiga_init(amiga_t *a, uint8_t *chip_ram, const uint8_t *rom, uint32_t rom_size);
/* Reset the chips only (what the 68k RESET instruction does). */
void amiga_reset_chips(amiga_t *a);
/* Put an ADF (ADF_SIZE bytes, kept by the caller) in DF0, or eject with NULL. */
void amiga_insert_disk(amiga_t *a, uint8_t *adf, bool write_protected);
/* Map an extended ROM at $E00000 (call before amiga_start_cpu). */
void amiga_set_ext_rom(amiga_t *a, const uint8_t *rom, uint32_t size);
/* Full reset: chips, then the CPU (which fetches SSP/PC through the overlay). */
void amiga_reset(amiga_t *a);
void amiga_start_cpu(amiga_t *a);

/* Recompute the interrupt level after INTENA/INTREQ change; if it changed
 * while the CPU is running, the CPU sees it before its next instruction. */
void amiga_update_irq(amiga_t *a);

/* Overlay (ROM mapped at $0) follows CIA-A PA0 (/OVL). */
bool amiga_overlay(const amiga_t *a);

/* Advance the chipset and CIAs by one raster line. */
void amiga_run_line(amiga_t *a);
/* Run a whole frame (PAL_LINES_PER_FRAME lines). */
void amiga_run_frame(amiga_t *a);

/* Horizontal beam position (colour clocks) right now, for VHPOSR. */
uint16_t amiga_hpos(const amiga_t *a);
/* Move the port 1 mouse (JOY0DAT counters wrap at 8 bits, as on hardware). */
void amiga_mouse_move(amiga_t *a, int dx, int dy);

/* Highest pending interrupt level (0-6) for the CPU's IPL pins. */
int amiga_irq_level(const amiga_t *a);

#endif
