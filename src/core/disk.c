#include "disk.h"

#include "amiga.h"

#define ADK_WORDSYNC (1u << 10)
#define DMA_DSK      (1u << 4)

/* 6334 words per turn, 5 turns a second, 15625 lines a second. */
#define WORDS_PER_SEC (MFM_TRACK_WORDS * 5u)
#define LINES_PER_SEC 15625u

void disk_reset(amiga_t *a)
{
    uint32_t speed = a->disk.speed ? a->disk.speed : 1;
    a->disk = (disk_t){0};
    a->disk.speed = speed;
    a->disk.sync = MFM_SYNC;
}

void disk_write_len(amiga_t *a, uint16_t v)
{
    disk_t *d = &a->disk;
    if (!(v & 0x8000)) {                       /* DMAEN clear: stop */
        d->active = d->armed = false;
        d->len = v;
        return;
    }
    if (d->armed && (d->len & 0x8000)) {       /* second write: go */
        d->active = true;
        d->writing = (v & 0x4000) != 0;
        d->remaining = v & 0x3FFF;
        d->waiting_sync = !d->writing && (a->custom.adkcon & ADK_WORDSYNC);
        d->armed = false;
    } else {
        d->armed = true;
    }
    d->len = v;
}

uint16_t disk_read_bytr(amiga_t *a)
{
    disk_t *d = &a->disk;
    uint16_t v = (uint16_t)(0x8000 | (d->last_word & 0xFF));   /* byte ready */
    if (d->active) v |= 0x4000;
    if (d->writing) v |= 0x2000;
    if (d->word_equal) v |= 0x1000;
    return v;
}

static void finish(amiga_t *a)
{
    a->disk.active = false;
    if (a->disk.writing) floppy_flush(&a->df0);
    custom_raise(a, INT_DSKBLK);
}

static void one_word(amiga_t *a)
{
    disk_t *d = &a->disk;
    floppy_t *f = &a->df0;
    bool dma = d->active && (a->custom.dmacon & DMA_EN) && (a->custom.dmacon & DMA_DSK);

    if (dma && d->writing) {
        uint32_t p = d->pt & (CHIP_RAM_SIZE - 2);
        floppy_write_word(f, (uint16_t)(a->chip_ram[p] << 8 | a->chip_ram[p + 1]));
        d->pt += 2;
        if (--d->remaining == 0) finish(a);
    } else {
        uint16_t w = floppy_read_word(f);
        d->last_word = w;
        d->word_equal = (w == d->sync);
        if (d->word_equal) custom_raise(a, INT_DSKSYN);
        if (dma) {
            if (d->waiting_sync) {
                if (d->word_equal) d->waiting_sync = false;   /* data starts after sync */
            } else {
                uint32_t p = d->pt & (CHIP_RAM_SIZE - 2);
                a->chip_ram[p] = (uint8_t)(w >> 8);
                a->chip_ram[p + 1] = (uint8_t)w;
                d->pt += 2;
                if (--d->remaining == 0) finish(a);
            }
        }
    }
    if (floppy_advance(f)) cia_flag(&a->cia_b);          /* index pulse */
}

void disk_run_line(amiga_t *a)
{
    disk_t *d = &a->disk;
    if (!floppy_spinning(&a->df0)) { d->word_equal = false; return; }
    /* A zero-length transfer ends at once. */
    if (d->active && d->remaining == 0) finish(a);
    d->accum += WORDS_PER_SEC * d->speed;
    while (d->accum >= LINES_PER_SEC) {
        d->accum -= LINES_PER_SEC;
        one_word(a);
    }
}
