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

/* More register offsets */
#define R_COPCON   0x02E
#define R_BLTCON0  0x040
#define R_BLTDDAT  0x000      /* (read-only, not used) */
#define R_COP2LCH  0x084
#define R_COPJMP1  0x088
#define R_COPJMP2  0x08A
#define R_DIWSTRT  0x08E
#define R_DIWSTOP  0x090
#define R_DDFSTRT  0x092
#define R_DDFSTOP  0x094
#define R_BPL1PTH  0x0E0
#define R_BPLCON0  0x100
#define R_BPLCON1  0x102
#define R_BPLCON2  0x104
#define R_BPLCON3  0x106
#define R_BPL1MOD  0x108
#define R_BPL2MOD  0x10A
#define R_BPLCON4  0x10C
#define R_DIWHIGH  0x1E4
#define R_FMODE    0x1FC
#define R_CLXDAT   0x00E
#define R_JOYTEST  0x036
#define R_SPR0PTH  0x120      /* SPRxPTH/L: 0x120 + 4x                 */
#define R_SPR0POS  0x140      /* SPRxPOS/CTL/DATA/DATB: 0x140 + 8x      */

/* DMACON bits */
#define DMA_BPL    (1u << 8)
#define DMA_COP    (1u << 7)
#define DMA_BLT    (1u << 6)
#define DMA_SPR    (1u << 5)
#define DMA_EN     (1u << 9)
#define DMA_BZERO  (1u << 13)

typedef struct copper {
    uint32_t lc1, lc2;        /* COP1LC / COP2LC                        */
    uint32_t pc;              /* next instruction                       */
    uint16_t wait_v, wait_h;  /* position the copper is waiting for     */
    uint16_t mask_v, mask_h;
    uint8_t  state;           /* COP_RUN, COP_WAIT, COP_HALT            */
    uint8_t  resume_next_line;/* waited for the end of a line           */
} copper_t;

typedef struct sprite {
    uint32_t pt;              /* SPRxPT, advanced by sprite DMA           */
    uint16_t pos, ctl;        /* SPRxPOS / SPRxCTL                        */
    uint16_t data[4], datb[4];/* up to 64 pixels (AGA FMODE)              */
    uint16_t vstart, vstop;   /* lines                                    */
    uint16_t hstart;          /* hires pixels from beam position 0        */
    uint8_t  armed;           /* shown on lines while set                 */
    uint8_t  dma;             /* DMA state: idle, waiting, drawing        */
} sprite_t;

typedef struct custom {
    uint16_t regs[0x100];     /* last value written, indexed by offset/2 */
    uint16_t dmacon, intena, intreq, adkcon;
    uint16_t vpos, hpos;      /* beam position (lines, colour clocks)   */
    uint16_t lof;             /* long-frame bit (interlace)             */
    uint32_t frame;           /* frames completed since reset           */

    copper_t copper;
    uint32_t bplpt[8];        /* bitplane pointers, advanced by DMA     */
    uint32_t palette[256];    /* AGA palette, 0x00RRGGBB                */
    uint16_t diw_vstart, diw_vstop, diw_hstart, diw_hstop;
    uint8_t  diwhigh_valid;
    sprite_t spr[8];
    uint8_t  joy0x, joy0y;    /* mouse counters (JOY0DAT), port 1       */
    uint8_t  joy1x, joy1y;    /* JOY1DAT, port 2                        */

    /* blitter */
    uint32_t bltpt[4];        /* A, B, C, D pointers                    */
    uint16_t bltdat[3];       /* A, B, C data registers                 */
    int16_t  bltmod[4];       /* A, B, C, D modulos                     */
    uint16_t blt_ahold, blt_bhold;
    uint16_t blt_sizv, blt_sizh;
    uint32_t blits;           /* count, for statistics                  */
} custom_t;

void     custom_reset(struct amiga *a);
uint16_t custom_read(struct amiga *a, uint32_t reg);
void     custom_write(struct amiga *a, uint32_t reg, uint16_t v);
/* Raise interrupt request bits (as hardware does). */
void     custom_raise(struct amiga *a, uint16_t bits);
/* Level 0-6 from INTENA & INTREQ. */
int      custom_irq_level(const custom_t *c);

/* blitter.c: runs a whole blit at once (h rows x w words). */
void     blitter_start(struct amiga *a, unsigned h, unsigned w);
/* copper.c */
void     copper_jump(struct amiga *a, int list);      /* 1 or 2 */
void     copper_run_line(struct amiga *a);           /* at the start of each line */
/* display.c */
void     display_write_color(custom_t *c, unsigned reg, uint16_t v);
void     display_update_diw(custom_t *c);
void     display_line(struct amiga *a);               /* render the current line */
/* sprite.c */
void     sprite_write(struct amiga *a, uint32_t reg, uint16_t v);  /* $120-$17E */
void     sprite_dma_line(struct amiga *a);            /* fetches for the current line */
/* Draw armed sprites over row[xmin, xmax); pfm[x] has bit 0 set where
 * playfield 1 is opaque, bit 1 where playfield 2 (or a single playfield) is. */
void     sprite_render(struct amiga *a, uint32_t *row, const uint8_t *pfm, int xmin, int xmax);

#endif
