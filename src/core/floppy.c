#include "floppy.h"

#define PRB_STEP 0x01
#define PRB_DIR  0x02           /* 1 = outwards, towards cylinder 0 */
#define PRB_SIDE 0x04           /* 0 = upper head                    */
#define PRB_SEL0 0x08
#define PRB_MTR  0x80

static int current_track(const floppy_t *f) { return f->cylinder * 2 + f->side; }

void floppy_flush(floppy_t *f)
{
    if (f->track_written && f->image && f->track_loaded >= 0) {
        if (mfm_decode_track(f->track, MFM_TRACK_WORDS,
                             f->image + f->track_loaded * ADF_TRACK_BYTES, f->track_loaded))
            f->dirty = true;
    }
    f->track_written = false;
}

/* Make sure track[] holds the track under the head. */
static void load_track(floppy_t *f)
{
    int t = current_track(f);
    if (t == f->track_loaded) return;
    floppy_flush(f);
    f->track_loaded = t;
    if (f->image) mfm_encode_track(f->track, f->image + t * ADF_TRACK_BYTES, t);
}

void floppy_reset(floppy_t *f)
{
    uint8_t *image = f->image;
    bool wp = f->write_protected, dirty = f->dirty;
    floppy_flush(f);
    *f = (floppy_t){0};
    f->image = image;
    f->write_protected = wp;
    f->dirty = dirty;
    f->last_prb = 0xFF;
    f->track_loaded = -1;
}

void floppy_insert(floppy_t *f, uint8_t *adf, bool write_protected)
{
    floppy_eject(f);
    f->image = adf;
    f->write_protected = write_protected;
    f->dirty = false;
    f->track_loaded = -1;
}

void floppy_eject(floppy_t *f)
{
    floppy_flush(f);
    f->image = 0;
    f->changed_line = false;
    f->track_loaded = -1;
}

void floppy_control(floppy_t *f, uint8_t prb)
{
    bool was_selected = f->selected;
    f->selected = !(prb & PRB_SEL0);
    f->side = (prb & PRB_SIDE) ? 0 : 1;
    /* The motor line is latched when the drive is selected. */
    if (f->selected && !was_selected) f->motor = !(prb & PRB_MTR);
    /* The head steps on the rising edge of /STEP. */
    if (f->selected && !(f->last_prb & PRB_STEP) && (prb & PRB_STEP)) {
        if (prb & PRB_DIR) { if (f->cylinder > 0) f->cylinder--; }
        else if (f->cylinder < 79) f->cylinder++;
        if (f->image) f->changed_line = true;      /* stepping clears /CHNG */
    }
    f->last_prb = prb;
}

uint8_t floppy_status(const floppy_t *f)
{
    uint8_t v = 0xFF;
    if (!f->selected) return v;
    if (!f->changed_line) v &= (uint8_t)~0x04;                  /* /CHNG */
    if (!f->image || f->write_protected) v &= (uint8_t)~0x08;   /* /WPRO */
    if (f->cylinder == 0) v &= (uint8_t)~0x10;                  /* /TK0  */
    if (f->motor) v &= (uint8_t)~0x20;                          /* /RDY  */
    return v;
}

bool floppy_spinning(const floppy_t *f) { return f->motor && f->image; }

uint16_t floppy_read_word(floppy_t *f)
{
    if (!floppy_spinning(f) || !f->selected) return 0;
    load_track(f);
    return f->track[f->pos];
}

void floppy_write_word(floppy_t *f, uint16_t w)
{
    if (!floppy_spinning(f) || !f->selected || f->write_protected) return;
    load_track(f);
    f->track[f->pos] = w;
    f->track_written = true;
}

bool floppy_advance(floppy_t *f)
{
    if (!floppy_spinning(f)) return false;
    if (++f->pos < MFM_TRACK_WORDS) return false;
    f->pos = 0;
    return true;
}
