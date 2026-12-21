/*
 * sprite.c - the eight hardware sprites: Alice's sprite DMA and Lisa's
 * sprite pixels, one line at a time.
 *
 * DMA: at the first line after vertical blank each sprite fetches its
 * control words (SPRxPOS, SPRxCTL) from SPRxPT. From VSTART it fetches one
 * line of data per line until VSTOP, where it fetches the next pair of
 * control words instead (that is how one sprite is reused further down
 * the screen). Writing SPRxCTL disarms a sprite and writing SPRxDATA arms
 * it, so the CPU or copper can also drive the registers directly.
 *
 * Supported: 16/32/64-pixel wide sprites (FMODE), lores/hires/superhires
 * sprite pixels (superhires drawn as hires), attached pairs, AGA colour
 * banks (BPLCON4), playfield priority (BPLCON2), sprites in the border
 * (BRDSPRT). Not yet: collisions (CLXDAT reads 0), SSCAN2 line doubling.
 */
#include "amiga.h"
#include "custom.h"

#include <string.h>

enum { SPR_IDLE, SPR_WAIT, SPR_DRAW };

#define FIRST_DMA_LINE 25             /* PAL vertical blank ends here     */

static void decode_pos(sprite_t *s)
{
    uint16_t pos = s->pos, ctl = s->ctl;
    s->vstart = (uint16_t)((pos >> 8) | (ctl & 0x04) << 6 | (ctl & 0x40) << 3);
    s->vstop  = (uint16_t)((ctl >> 8) | (ctl & 0x02) << 7 | (ctl & 0x20) << 4);
    /* In hires pixels: SH10-SH3 in POS, SH2 in CTL bit 0 (lores), SH1 in
     * CTL bit 4 (hires). SH0 (superhires) is dropped. */
    s->hstart = (uint16_t)(((pos & 0xFF) << 2) | (ctl & 1) << 1 | ((ctl >> 4) & 1));
}

void sprite_write(struct amiga *a, uint32_t reg, uint16_t v)
{
    custom_t *c = &a->custom;
    if (reg < R_SPR0POS) {                    /* SPRxPTH / SPRxPTL */
        sprite_t *s = &c->spr[(reg - R_SPR0PTH) >> 2];
        s->pt = (reg & 2) ? ((s->pt & 0x1F0000) | (v & 0xFFFE))
                          : ((s->pt & 0xFFFF) | (uint32_t)(v & 0x1F) << 16);
        return;
    }
    sprite_t *s = &c->spr[(reg - R_SPR0POS) >> 3];
    switch (reg & 6) {
    case 0: s->pos = v; decode_pos(s); break;
    case 2: s->ctl = v; s->armed = 0; decode_pos(s); break;
    case 4: s->data[0] = v; s->armed = 1; break;
    case 6: s->datb[0] = v; break;
    }
}

static uint16_t rd(amiga_t *a, uint32_t p)
{
    p &= CHIP_RAM_SIZE - 2;
    return (uint16_t)(a->chip_ram[p] << 8 | a->chip_ram[p + 1]);
}

/* Sprite width in words from FMODE bits 3-2: 16, 32, 32 or 64 pixels. */
static unsigned sprite_words(const custom_t *c)
{
    static const uint8_t w[4] = {1, 2, 2, 4};
    return w[(c->regs[R_FMODE >> 1] >> 2) & 3];
}

void sprite_dma_line(struct amiga *a)
{
    custom_t *c = &a->custom;
    if (c->vpos == 0) {                       /* a new frame: start over */
        for (int i = 0; i < 8; i++)
            if (c->spr[i].dma != SPR_IDLE) { c->spr[i].dma = SPR_IDLE; c->spr[i].armed = 0; }
        return;
    }
    if (c->vpos < FIRST_DMA_LINE) return;
    if ((c->dmacon & (DMA_EN | DMA_SPR)) != (DMA_EN | DMA_SPR)) return;

    unsigned words = sprite_words(c);
    for (int i = 0; i < 8; i++) {
        sprite_t *s = &c->spr[i];
        int fetch_ctl = 0;
        if (c->vpos == FIRST_DMA_LINE && s->dma == SPR_IDLE) fetch_ctl = 1;
        else if (s->dma == SPR_WAIT && c->vpos == s->vstart) s->dma = SPR_DRAW;
        if (s->dma == SPR_DRAW && c->vpos == s->vstop) fetch_ctl = 1;

        if (fetch_ctl) {
            /* Control words are as wide as the sprite: POS is the first word
             * of the first unit, CTL the first word of the second. */
            s->pos = rd(a, s->pt);
            s->ctl = rd(a, s->pt + words * 2);
            s->pt += words * 4;
            s->armed = 0;
            decode_pos(s);
            s->dma = SPR_WAIT;
        } else if (s->dma == SPR_DRAW) {
            for (unsigned w = 0; w < 4; w++) {
                s->data[w] = w < words ? rd(a, s->pt + w * 2) : 0;
                s->datb[w] = w < words ? rd(a, s->pt + (words + w) * 2) : 0;
            }
            s->pt += words * 4;
            s->armed = 1;
        }
    }
}

/* Paint sprite s's 2-bit pixels into val[] (hires output pixels). */
static void paint(const custom_t *c, const sprite_t *s, uint8_t *val, int px_w)
{
    unsigned npix = sprite_words(c) * 16;
    int x0 = (int)s->hstart - DISPLAY_X0 * 2;
    for (unsigned i = 0; i < npix; i++) {
        unsigned w = i >> 4, b = 15 - (i & 15);
        uint8_t v = (uint8_t)(((s->data[w] >> b) & 1) | ((s->datb[w] >> b) & 1) << 1);
        if (!v) continue;
        for (int k = 0; k < px_w; k++) {
            int x = x0 + (int)i * px_w + k;
            if (x >= 0 && x < DISPLAY_W) val[x] = v;
        }
    }
}

void sprite_render(struct amiga *a, uint32_t *row, const uint8_t *pfm, int xmin, int xmax)
{
    custom_t *c = &a->custom;
    int any = 0;
    for (int i = 0; i < 8; i++) any |= c->spr[i].armed;
    if (!any) return;

    uint16_t con3 = c->regs[R_BPLCON3 >> 1], con2 = c->regs[R_BPLCON2 >> 1];
    uint16_t con4 = c->regs[R_BPLCON4 >> 1];
    if ((con3 & 0x0002) && (c->regs[R_BPLCON0 >> 1] & 1)) { xmin = 0; xmax = DISPLAY_W; }  /* BRDSPRT */
    if (xmin < 0) xmin = 0;
    if (xmax > DISPLAY_W) xmax = DISPLAY_W;
    if (xmin >= xmax) return;

    unsigned spres = (con3 >> 6) & 3;         /* 0 (ECS default) and 1: lores */
    int px_w = spres >= 2 ? 1 : 2;
    unsigned ebase = ((con4 >> 4) & 0xF) * 16, obase = (con4 & 0xF) * 16;
    unsigned pf1p = con2 & 7, pf2p = (con2 >> 3) & 7;

    static uint8_t ev[DISPLAY_W], od[DISPLAY_W];
    for (int pair = 3; pair >= 0; pair--) {   /* pair 0 is painted last: in front */
        const sprite_t *se = &c->spr[pair * 2], *so = &c->spr[pair * 2 + 1];
        if (!se->armed && !so->armed) continue;
        memset(ev + xmin, 0, (size_t)(xmax - xmin));
        memset(od + xmin, 0, (size_t)(xmax - xmin));
        if (se->armed) paint(c, se, ev, px_w);
        if (so->armed) paint(c, so, od, px_w);
        int attached = so->armed && (so->ctl & 0x80);

        for (int x = xmin; x < xmax; x++) {
            unsigned idx;
            if (attached) {
                unsigned v = (unsigned)od[x] << 2 | ev[x];
                if (!v) continue;
                idx = obase + v;
            } else if (ev[x]) idx = ebase + (unsigned)pair * 4 + ev[x];
            else if (od[x])   idx = obase + (unsigned)pair * 4 + od[x];
            else continue;
            /* A playfield with priority code n is in front of pairs >= n. */
            if ((pfm[x] & 1) && (unsigned)pair >= pf1p) continue;
            if ((pfm[x] & 2) && (unsigned)pair >= pf2p) continue;
            row[x] = c->palette[idx & 0xFF];
        }
    }
}
