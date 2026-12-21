/*
 * custom.h - custom chip registers ($DFF000): Alice (AGA Agnus),
 * Lisa (AGA Denise) and Paula.
 *
 * Implemented: DMACON / INTENA / INTREQ / ADKCON set-clear semantics,
 * the PAL beam counter (VPOSR/VHPOSR), chip ID registers and interrupt
 * level decoding. Copper, blitter, bitplane DMA, audio and disk are
 * still to come (see docs/ROADMAP.md).
 */
#ifndef CUSTOM_H
#define CUSTOM_H

#include <stdint.h>

struct amiga;

/* Register offsets from $DFF000 */
#define R_DMACONR  0x002
#define R_VPOSR    0x004
#define R_VHPOSR   0x006
#define R_JOY0DAT  0x00A
#define R_JOY1DAT  0x00C
#define R_ADKCONR  0x010
#define R_POTGOR   0x016
#define R_INTENAR  0x01C
#define R_INTREQR  0x01E
#define R_VPOSW    0x02A
#define R_COP1LCH  0x080
#define R_DENISEID 0x07C
#define R_DMACON   0x096
#define R_INTENA   0x09A
#define R_INTREQ   0x09C
#define R_ADKCON   0x09E
#define R_COLOR00  0x180

/* INTREQ / INTENA bits */
#define INT_TBE    (1u << 0)
#define INT_DSKBLK (1u << 1)
#define INT_SOFT   (1u << 2)
#define INT_PORTS  (1u << 3)   /* CIA-A, level 2 */
#define INT_COPER  (1u << 4)
#define INT_VERTB  (1u << 5)
#define INT_BLIT   (1u << 6)
#define INT_AUD0   (1u << 7)
#define INT_RBF    (1u << 11)
#define INT_DSKSYN (1u << 12)
#define INT_EXTER  (1u << 13)  /* CIA-B, level 6 */
#define INT_INTEN  (1u << 14)  /* master enable  */

/* Chip IDs: Alice PAL in VPOSR bits 14-8, Lisa in DENISEID. */
#define ALICE_ID_PAL  0x22
#define ALICE_ID_NTSC 0x32
#define LISA_ID       0x00F8

typedef struct custom {
    uint16_t regs[0x100];     /* last value written, indexed by offset/2 */
    uint16_t dmacon, intena, intreq, adkcon;
    uint16_t vpos, hpos;      /* beam position (lines, colour clocks)   */
    uint16_t lof;             /* long-frame bit (interlace)             */
    uint32_t frame;           /* frames completed since reset           */
} custom_t;

void     custom_reset(struct amiga *a);
uint16_t custom_read(struct amiga *a, uint32_t reg);
void     custom_write(struct amiga *a, uint32_t reg, uint16_t v);
/* Raise interrupt request bits (as hardware does). */
void     custom_raise(struct amiga *a, uint16_t bits);
/* Level 0-6 from INTENA & INTREQ. */
int      custom_irq_level(const custom_t *c);

#endif
