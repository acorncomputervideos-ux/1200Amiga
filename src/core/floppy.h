/*
 * floppy.h - the A1200's internal 3.5" DD drive (DF0).
 *
 * The drive holds an ADF image and presents it as spinning MFM tracks.
 * CIA-B port B drives it: 0 /STEP, 1 DIR, 2 /SIDE, 3-6 /SEL0-3, 7 /MTR.
 * CIA-A port A reads back: 2 /CHNG, 3 /WPRO, 4 /TK0, 5 /RDY. Each turn of
 * the disk pulses /INDEX into CIA-B's FLAG input.
 *
 * /CHNG goes low when a disk is removed and stays low until the head is
 * stepped with a disk inserted, as on the real drive.
 */
#ifndef FLOPPY_H
#define FLOPPY_H

#include <stdbool.h>
#include <stdint.h>

#include "mfm.h"

typedef struct floppy {
    uint8_t  cylinder;          /* head position, 0-79              */
    uint8_t  side;              /* 0 = lower head, 1 = upper        */
    bool     motor;
    bool     selected;
    bool     changed_line;      /* /CHNG level: true = high         */
    uint8_t  last_prb;          /* to find /STEP edges              */

    uint8_t *image;             /* ADF_SIZE bytes, or NULL (empty)  */
    bool     write_protected;
    bool     dirty;             /* image changed since inserted     */

    uint16_t track[MFM_TRACK_WORDS];
    int      track_loaded;      /* which track is in track[], or -1 */
    bool     track_written;     /* track[] modified by disk DMA     */
    uint32_t pos;               /* word under the head              */
} floppy_t;

void    floppy_reset(floppy_t *f);          /* keeps the disk */
void    floppy_insert(floppy_t *f, uint8_t *adf, bool write_protected);
void    floppy_eject(floppy_t *f);
/* CIA-B port B changed. */
void    floppy_control(floppy_t *f, uint8_t prb);
/* Levels of CIA-A PA2-PA5 (other bits returned high). */
uint8_t floppy_status(const floppy_t *f);

/* The disk surface, for Paula's disk controller. Reading gives 0 when no
 * disk is spinning under a selected head. */
bool     floppy_spinning(const floppy_t *f);
uint16_t floppy_read_word(floppy_t *f);
void     floppy_write_word(floppy_t *f, uint16_t w);
/* Move one word on; returns true when the index hole passes. */
bool     floppy_advance(floppy_t *f);
/* Store a track changed by disk DMA back into the ADF image. */
void     floppy_flush(floppy_t *f);

#endif
