/*
 * copper.c - the copper co-processor, run with line granularity.
 *
 * At the start of every line the copper runs until it reaches a WAIT for a
 * later line. A WAIT for a horizontal position on the current line counts
 * as already reached, so mid-line changes take effect from the start of
 * the line (good enough for the OS; split-line effects come later).
 *
 * WAIT $xxDF-$xxE2 (the end of a line) resumes on the next line: on real
 * hardware the following fetch lands after the line wraps, which is how
 * copper lists reach lines past 255.
 */
#include "amiga.h"
#include "custom.h"

enum { COP_RUN, COP_WAIT, COP_HALT };

#define MAX_INSNS_PER_LINE 112   /* a line has room for ~113 copper fetches */

static uint16_t rd(amiga_t *a, uint32_t p)
{
    p &= CHIP_RAM_SIZE - 2;
    return (uint16_t)(a->chip_ram[p] << 8 | a->chip_ram[p + 1]);
}

void copper_jump(amiga_t *a, int list)
{
    copper_t *cp = &a->custom.copper;
    cp->pc = list == 2 ? cp->lc2 : cp->lc1;
    cp->state = COP_RUN;
    cp->resume_next_line = 0;
}

/* Has the beam reached (v, h) under the masks? Only V7-V0 are compared. */
static int reached(const custom_t *c, uint16_t v, uint16_t h, uint16_t mv, uint16_t mh)
{
    uint16_t bv = c->vpos & 0xFF & mv;
    v &= mv;
    if (bv != v) return bv > v;
    (void)h; (void)mh;          /* same line: treated as reached */
    return 1;
}

static int is_end_of_line(uint16_t h, uint16_t mh) { return (h & mh) >= 0xDE; }

void copper_run_line(amiga_t *a)
{
    custom_t *c = &a->custom;
    copper_t *cp = &c->copper;
    if (!(c->dmacon & DMA_EN) || !(c->dmacon & DMA_COP)) return;

    if (cp->state == COP_WAIT) {
        if (cp->resume_next_line) {
            cp->resume_next_line = 0;
            cp->state = COP_RUN;
        } else if (reached(c, cp->wait_v, cp->wait_h, cp->mask_v, cp->mask_h)) {
            cp->state = COP_RUN;
        } else {
            return;
        }
    }

    for (int n = 0; n < MAX_INSNS_PER_LINE && cp->state == COP_RUN; n++) {
        uint16_t ir1 = rd(a, cp->pc), ir2 = rd(a, cp->pc + 2);
        cp->pc += 4;
        if (!(ir1 & 1)) {                                  /* MOVE */
            uint16_t reg = ir1 & 0x1FE;
            int danger = c->regs[R_COPCON >> 1] & 2;
            if (reg < 0x40 && !(danger && reg >= 0x20)) { cp->state = COP_HALT; break; }
            custom_write(a, reg, ir2);
            continue;
        }
        uint16_t v = ir1 >> 8, h = ir1 & 0xFE;
        uint16_t mv = (uint16_t)(((ir2 >> 8) & 0x7F) | 0x80), mh = ir2 & 0xFE;
        if (ir1 == 0xFFFF && ir2 == 0xFFFE) { cp->state = COP_HALT; break; }   /* end of list */
        if (!(ir2 & 1)) {                                  /* WAIT */
            if (reached(c, v, h, mv, mh) && (c->vpos & 0xFF & mv) == (v & mv) && is_end_of_line(h, mh)) {
                cp->state = COP_WAIT;                      /* resume after the line wraps */
                cp->resume_next_line = 1;
                break;
            }
            if (!reached(c, v, h, mv, mh)) {
                cp->state = COP_WAIT;
                cp->wait_v = v; cp->wait_h = h; cp->mask_v = mv; cp->mask_h = mh;
                break;
            }
        } else {                                           /* SKIP */
            if (reached(c, v, h, mv, mh)) cp->pc += 4;
        }
    }
}
