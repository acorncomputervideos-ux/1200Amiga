/*
 * blitter.c - the Agnus/Alice blitter.
 *
 * Area mode (four channels, shifts, first/last word masks, ascending and
 * descending, inclusive/exclusive fill) and line mode. A blit completes
 * as soon as BLTSIZE is written: BBUSY is never seen set and the
 * interrupt is raised straight away. Timing-exact blits come later.
 */
#include "amiga.h"
#include "custom.h"

#define CHIP_MASK (CHIP_RAM_SIZE - 2)     /* word-aligned chip RAM address */

#define CON0_USEA (1u << 11)
#define CON0_USEB (1u << 10)
#define CON0_USEC (1u << 9)
#define CON0_USED (1u << 8)
#define CON1_LINE (1u << 0)
#define CON1_DESC (1u << 1)
#define CON1_FCI  (1u << 2)
#define CON1_IFE  (1u << 3)
#define CON1_EFE  (1u << 4)

static uint16_t rd(amiga_t *a, uint32_t p)
{
    p &= CHIP_MASK;
    return (uint16_t)(a->chip_ram[p] << 8 | a->chip_ram[p + 1]);
}

static void wr(amiga_t *a, uint32_t p, uint16_t v)
{
    p &= CHIP_MASK;
    a->chip_ram[p] = (uint8_t)(v >> 8);
    a->chip_ram[p + 1] = (uint8_t)v;
}

/* The 8 minterms: bit n of mt selects the term for (A,B,C) = n. */
static uint16_t minterm(uint8_t mt, uint16_t A, uint16_t B, uint16_t C)
{
    uint16_t d = 0;
    if (mt & 0x01) d |= ~A & ~B & ~C;
    if (mt & 0x02) d |= ~A & ~B &  C;
    if (mt & 0x04) d |= ~A &  B & ~C;
    if (mt & 0x08) d |= ~A &  B &  C;
    if (mt & 0x10) d |=  A & ~B & ~C;
    if (mt & 0x20) d |=  A & ~B &  C;
    if (mt & 0x40) d |=  A &  B & ~C;
    if (mt & 0x80) d |=  A &  B &  C;
    return d;
}

/* Area fill, right to left within the word; carry runs along the row. */
static uint16_t fill(uint16_t d, int *carry, int inclusive)
{
    uint16_t out = 0;
    for (int i = 0; i < 16; i++) {
        int bit = (d >> i) & 1;
        int o;
        if (inclusive) { o = *carry | bit; *carry ^= bit; }
        else           { *carry ^= bit; o = *carry; }
        out |= (uint16_t)(o << i);
    }
    return out;
}

static void blit_area(amiga_t *a, unsigned h, unsigned w)
{
    custom_t *c = &a->custom;
    uint16_t con0 = c->regs[R_BLTCON0 >> 1], con1 = c->regs[(R_BLTCON0 + 2) >> 1];
    uint16_t fwm = c->regs[0x044 >> 1], lwm = c->regs[0x046 >> 1];
    unsigned ash = con0 >> 12, bsh = con1 >> 12;
    uint8_t mt = (uint8_t)con0;
    int desc = (con1 & CON1_DESC) != 0;
    int fill_on = (con1 & (CON1_IFE | CON1_EFE)) != 0;
    int step = desc ? -2 : 2;
    uint32_t pa = c->bltpt[0], pb = c->bltpt[1], pc = c->bltpt[2], pd = c->bltpt[3];
    int zero = 1;

    for (unsigned y = 0; y < h; y++) {
        int carry = (con1 & CON1_FCI) != 0;
        for (unsigned x = 0; x < w; x++) {
            if (con0 & CON0_USEA) { c->bltdat[0] = rd(a, pa); pa += step; }
            if (con0 & CON0_USEB) { c->bltdat[1] = rd(a, pb); pb += step; }
            if (con0 & CON0_USEC) { c->bltdat[2] = rd(a, pc); pc += step; }

            uint16_t av = c->bltdat[0];
            if (x == 0) av &= fwm;
            if (x == w - 1) av &= lwm;
            uint16_t as, bs;
            if (!desc) {
                as = (uint16_t)(((uint32_t)c->blt_ahold << 16 | av) >> ash);
                bs = (uint16_t)(((uint32_t)c->blt_bhold << 16 | c->bltdat[1]) >> bsh);
            } else {
                as = (uint16_t)(((uint32_t)av << 16 | c->blt_ahold) >> (16 - ash));
                bs = (uint16_t)(((uint32_t)c->bltdat[1] << 16 | c->blt_bhold) >> (16 - bsh));
            }
            c->blt_ahold = av;
            c->blt_bhold = c->bltdat[1];

            uint16_t d = minterm(mt, as, bs, c->bltdat[2]);
            if (fill_on) d = fill(d, &carry, (con1 & CON1_IFE) != 0);
            if (d) zero = 0;
            if (con0 & CON0_USED) { wr(a, pd, d); pd += step; }
        }
        if (con0 & CON0_USEA) pa += desc ? -c->bltmod[0] : c->bltmod[0];
        if (con0 & CON0_USEB) pb += desc ? -c->bltmod[1] : c->bltmod[1];
        if (con0 & CON0_USEC) pc += desc ? -c->bltmod[2] : c->bltmod[2];
        if (con0 & CON0_USED) pd += desc ? -c->bltmod[3] : c->bltmod[3];
    }
    c->bltpt[0] = pa; c->bltpt[1] = pb; c->bltpt[2] = pc; c->bltpt[3] = pd;
    if (zero) c->dmacon |= DMA_BZERO; else c->dmacon &= (uint16_t)~DMA_BZERO;
}

/* Line mode, after UAE: A is the one-pixel brush, B the texture,
 * BLTAPT the error term, C/D walk the bitplane. */
static void blit_line(amiga_t *a, unsigned h)
{
    custom_t *c = &a->custom;
    uint16_t con0 = c->regs[R_BLTCON0 >> 1], con1 = c->regs[(R_BLTCON0 + 2) >> 1];
    uint8_t mt = (uint8_t)con0;
    unsigned ashift = con0 >> 12, bshift = con1 >> 12;
    uint16_t texture = (uint16_t)((c->bltdat[1] >> bshift) | (c->bltdat[1] << ((16 - bshift) & 15)));
    int sign = (con1 & 0x40) != 0, sing = (con1 & 0x02) != 0;
    int sud = (con1 & 0x10) != 0, sul = (con1 & 0x08) != 0, aul = (con1 & 0x04) != 0;
    int dotted = 0, zero = 1;
    uint32_t pc = c->bltpt[2], pd = c->bltpt[3];
    int16_t err = (int16_t)c->bltpt[0];
    uint16_t brush = c->bltdat[0] & c->regs[0x044 >> 1];

#define INCX() do { if (++ashift == 16) { ashift = 0; pc += 2; } } while (0)
#define DECX() do { if (ashift-- == 0) { ashift = 15; pc -= 2; } } while (0)
#define INCY() do { pc += c->bltmod[2]; dotted = 0; } while (0)
#define DECY() do { pc -= c->bltmod[2]; dotted = 0; } while (0)

    for (unsigned i = 0; i < h; i++) {
        if (con0 & CON0_USEC) c->bltdat[2] = rd(a, pc);
        uint16_t av = (uint16_t)(brush >> ashift);
        uint16_t bv = (texture & 1) ? 0xFFFF : 0;
        int draw = !sing || !dotted;
        uint16_t d = minterm(mt, av, bv, c->bltdat[2]);
        dotted = 1;

        if (con0 & CON0_USEA) err = (int16_t)(err + (sign ? c->bltmod[1] : c->bltmod[0]));
        if (!sign) {                       /* step along the minor axis */
            if (sud) { if (sul) DECY(); else INCY(); }
            else     { if (sul) DECX(); else INCX(); }
        }
        if (sud) { if (aul) DECX(); else INCX(); }   /* the major axis */
        else     { if (aul) DECY(); else INCY(); }
        sign = err < 0;
        texture = (uint16_t)(texture << 1 | texture >> 15);

        if (draw) { if (d) zero = 0; wr(a, pd, d); }
        pd = pc;
    }
#undef INCX
#undef DECX
#undef INCY
#undef DECY
    c->bltpt[0] = (uint32_t)(uint16_t)err;
    c->bltpt[2] = pc;
    c->bltpt[3] = pd;
    c->regs[R_BLTCON0 >> 1] = (uint16_t)((con0 & 0x0FFF) | ashift << 12);
    if (zero) c->dmacon |= DMA_BZERO; else c->dmacon &= (uint16_t)~DMA_BZERO;
}

void blitter_start(amiga_t *a, unsigned h, unsigned w)
{
    custom_t *c = &a->custom;
    c->blits++;
#ifdef BLIT_TRACE
    extern int printf(const char *, ...);
    printf("blit %u: con0=%04x con1=%04x h=%u w=%u A=%06x B=%06x C=%06x D=%06x mod=%d,%d,%d,%d fwm=%04x lwm=%04x adat=%04x bdat=%04x\n",
        c->blits, c->regs[R_BLTCON0>>1], c->regs[(R_BLTCON0+2)>>1], h, w, c->bltpt[0], c->bltpt[1], c->bltpt[2], c->bltpt[3],
        c->bltmod[0], c->bltmod[1], c->bltmod[2], c->bltmod[3], c->regs[0x44>>1], c->regs[0x46>>1], c->bltdat[0], c->bltdat[1]);
#endif
    c->blt_ahold = c->blt_bhold = 0;
    if (c->regs[(R_BLTCON0 + 2) >> 1] & CON1_LINE) blit_line(a, h);
    else blit_area(a, h, w);
    custom_raise(a, INT_BLIT);
    amiga_update_irq(a);
}
