#include "floppy.h"

#define PRB_STEP 0x01
#define PRB_DIR  0x02           /* 1 = outwards, towards cylinder 0 */
#define PRB_SEL0 0x08
#define PRB_MTR  0x80

void floppy_reset(floppy_t *f)
{
    *f = (floppy_t){0};
    f->last_prb = 0xFF;
}

void floppy_control(floppy_t *f, uint8_t prb)
{
    bool was_selected = f->selected;
    f->selected = !(prb & PRB_SEL0);
    /* The motor line is latched when the drive is selected. */
    if (f->selected && !was_selected) f->motor = !(prb & PRB_MTR);
    /* The head steps on the rising edge of /STEP. */
    if (f->selected && !(f->last_prb & PRB_STEP) && (prb & PRB_STEP)) {
        if (prb & PRB_DIR) { if (f->cylinder > 0) f->cylinder--; }
        else if (f->cylinder < 79) f->cylinder++;
    }
    f->last_prb = prb;
}

uint8_t floppy_status(const floppy_t *f)
{
    uint8_t v = 0xFF;
    if (!f->selected) return v;
    if (!f->disk_in) v &= (uint8_t)~0x04;          /* /CHNG: no disk          */
    if (!f->disk_in) v &= (uint8_t)~0x08;          /* /WPRO                   */
    if (f->cylinder == 0) v &= (uint8_t)~0x10;     /* /TK0                    */
    if (f->motor) v &= (uint8_t)~0x20;             /* /RDY once spinning      */
    return v;
}
