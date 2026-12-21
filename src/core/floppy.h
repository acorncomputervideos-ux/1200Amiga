/*
 * floppy.h - the A1200's internal drive (DF0) as the CIAs see it.
 *
 * For now DF0 is an empty drive: it answers selection, spins its motor,
 * steps its head and reports track 0, and holds /CHNG low because no disk
 * is inserted. That is what Kickstart needs to reach "insert disk".
 * Reading ADF images (MFM encoding and disk DMA) comes next.
 *
 * CIA-B port B drives the drives: 0 /STEP, 1 DIR, 2 /SIDE, 3-6 /SEL0-3,
 * 7 /MTR. CIA-A port A reads back: 2 /CHNG, 3 /WPRO, 4 /TK0, 5 /RDY.
 */
#ifndef FLOPPY_H
#define FLOPPY_H

#include <stdbool.h>
#include <stdint.h>

typedef struct floppy {
    uint8_t cylinder;      /* head position, 0-79           */
    bool    motor;
    bool    selected;
    bool    disk_in;       /* always false for now          */
    uint8_t last_prb;      /* to find /STEP edges           */
} floppy_t;

void    floppy_reset(floppy_t *f);
/* CIA-B port B changed. */
void    floppy_control(floppy_t *f, uint8_t prb);
/* Levels of CIA-A PA2-PA5 (other bits returned high). */
uint8_t floppy_status(const floppy_t *f);

#endif
