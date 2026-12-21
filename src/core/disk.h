/*
 * disk.h - Paula's disk controller: DMA between chip RAM and the drive.
 *
 * Registers: DSKPT ($020), DSKLEN ($024), DSKSYNC ($07E), DSKBYTR ($01A),
 * ADKCON WORDSYNC (bit 10). DSKLEN must be written twice with bit 15 set
 * to start a transfer; bit 14 selects writing. With WORDSYNC set a read
 * starts after the sync word passes the head.
 *
 * The disk turns at 300 rpm, about two MFM words per raster line. Setting
 * `speed` above 1 spins it faster (a "turbo" drive) for quicker loading.
 */
#ifndef DISK_H
#define DISK_H

#include <stdbool.h>
#include <stdint.h>

struct amiga;

typedef struct disk {
    uint32_t pt;               /* DSKPT                                   */
    uint16_t len;              /* last DSKLEN value written               */
    uint16_t sync;             /* DSKSYNC                                 */
    uint16_t remaining;        /* words left in the current transfer      */
    bool     armed;            /* first DSKLEN write seen                 */
    bool     active;           /* transfer running                        */
    bool     writing;
    bool     waiting_sync;
    bool     word_equal;       /* sync word just passed (DSKBYTR bit 12)  */
    uint16_t last_word;
    uint32_t accum;            /* fractional words per line               */
    uint32_t speed;            /* 1 = real speed                          */
} disk_t;

void     disk_reset(struct amiga *a);
void     disk_write_len(struct amiga *a, uint16_t v);
uint16_t disk_read_bytr(struct amiga *a);
/* Turn the disk for one raster line, moving data if DMA is on. */
void     disk_run_line(struct amiga *a);

#endif
