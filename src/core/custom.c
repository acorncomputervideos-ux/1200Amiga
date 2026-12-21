#include "custom.h"

#include "amiga.h"

void custom_reset(struct amiga *a)
{
    custom_t *c = &a->custom;
    *c = (custom_t){0};
    c->lof = 0x8000;
    c->regs[R_BPLCON3 >> 1] = 0x0C00;         /* PF2OF = 3: playfield 2 at colour 8 */
    c->regs[R_BPLCON4 >> 1] = 0x0011;         /* sprites use colours 16-31          */
    c->copper.state = 2;                      /* halted until DMA starts it         */
}

/* Registers with SET/CLR semantics: bit 15 chooses set (1) or clear (0). */
static uint16_t setclr(uint16_t old, uint16_t v)
{
    return (v & 0x8000) ? (uint16_t)(old | (v & 0x7FFF)) : (uint16_t)(old & ~v);
}

uint16_t custom_read(struct amiga *a, uint32_t reg)
{
    custom_t *c = &a->custom;
    switch (reg & 0x1FE) {
    case R_DMACONR: return c->dmacon;         /* BBUSY never set: blits are instant */
    case R_VPOSR:
        return (uint16_t)(c->lof | ALICE_ID_PAL << 8 | ((c->vpos >> 8) & 7));
    case R_VHPOSR:                            /* H counts during the line */
        return (uint16_t)((c->vpos & 0xFF) << 8 | (amiga_hpos(a) & 0xFF));
    case R_JOY0DAT: return (uint16_t)(c->joy0y << 8 | c->joy0x);
    case R_JOY1DAT: return (uint16_t)(c->joy1y << 8 | c->joy1x);
    case R_CLXDAT:  return 0x8000;            /* no collisions (not emulated) */
    case R_ADKCONR: return c->adkcon;
    case 0x01A:     return disk_read_bytr(a);     /* DSKBYTR */
    case R_POTGOR:                    /* bit 10: port 1 right button, low = pressed */
        return a->buttons & AMIGA_BTN_RMB ? 0xFB00 : 0xFF00;
    case R_INTENAR: return c->intena;
    case R_INTREQR: return c->intreq;
    case R_DENISEID: return LISA_ID;
    default:        return 0xFFFF;    /* write-only register: bus noise */
    }
}

void custom_write(struct amiga *a, uint32_t reg, uint16_t v)
{
    custom_t *c = &a->custom;
    reg &= 0x1FE;
    c->regs[reg >> 1] = v;
    /* Bitplane and blitter pointers: high word bits 20-16, low word bits 15-1. */
    if (reg >= R_BPL1PTH && reg < R_BPL1PTH + 32) {
        uint32_t *pt = &c->bplpt[(reg - R_BPL1PTH) >> 2];
        *pt = (reg & 2) ? ((*pt & 0x1F0000) | (v & 0xFFFE)) : ((*pt & 0xFFFF) | (uint32_t)(v & 0x1F) << 16);
        return;
    }
    if (reg >= 0x048 && reg < 0x058) {        /* BLTCPT, BLTBPT, BLTAPT, BLTDPT */
        static const uint8_t chan[4] = {2, 1, 0, 3};
        uint32_t *pt = &c->bltpt[chan[(reg - 0x048) >> 2]];
        *pt = (reg & 2) ? ((*pt & 0x1F0000) | (v & 0xFFFE)) : ((*pt & 0xFFFF) | (uint32_t)(v & 0x1F) << 16);
        return;
    }
    if (reg >= 0x180 && reg < 0x1C0) { display_write_color(c, reg, v); return; }
    if (reg >= R_SPR0PTH && reg < 0x180) { sprite_write(a, reg, v); return; }
    if (reg >= 0x0A0 && reg < 0x0E0) {        /* AUD0-AUD3 */
        if ((reg & 0xF) < 0xC) audio_write(a, reg, v);
        return;
    }

    switch (reg) {
    case R_DMACON: {
        uint16_t old = c->dmacon;
        c->dmacon = (uint16_t)((setclr(c->dmacon, v) & 0x07FF) | (c->dmacon & DMA_BZERO));
        if ((old ^ c->dmacon) & (DMA_EN | 0x000F)) audio_dmacon(a, old);
        break;
    }
    case 0x020: a->disk.pt = (a->disk.pt & 0xFFFF) | (uint32_t)(v & 0x1F) << 16; break;
    case 0x022: a->disk.pt = (a->disk.pt & 0x1F0000) | (v & 0xFFFE); break;
    case 0x024: disk_write_len(a, v); break;           /* DSKLEN  */
    case 0x07E: a->disk.sync = v; break;               /* DSKSYNC */
    case 0x058:                               /* BLTSIZE: start an OCS-size blit */
        blitter_start(a, (v >> 6) ? (v >> 6) : 1024, (v & 0x3F) ? (v & 0x3F) : 64);
        break;
    case 0x05C: c->blt_sizv = v & 0x7FFF; break;   /* BLTSIZV */
    case 0x05E:                               /* BLTSIZH: start an ECS-size blit */
        blitter_start(a, c->blt_sizv ? c->blt_sizv : 0x8000, (v & 0x7FF) ? (v & 0x7FF) : 0x800);
        break;
    case 0x05A:                               /* BLTCON0L: minterm only */
        c->regs[R_BLTCON0 >> 1] = (uint16_t)((c->regs[R_BLTCON0 >> 1] & 0xFF00) | (v & 0xFF));
        break;
    case 0x060: c->bltmod[2] = (int16_t)(v & 0xFFFE); break;
    case 0x062: c->bltmod[1] = (int16_t)(v & 0xFFFE); break;
    case 0x064: c->bltmod[0] = (int16_t)(v & 0xFFFE); break;
    case 0x066: c->bltmod[3] = (int16_t)(v & 0xFFFE); break;
    case 0x070: c->bltdat[2] = v; break;
    case 0x072: c->bltdat[1] = v; break;
    case 0x074: c->bltdat[0] = v; break;
    case 0x080: c->copper.lc1 = (c->copper.lc1 & 0xFFFF) | (uint32_t)(v & 0x1F) << 16; break;
    case 0x082: c->copper.lc1 = (c->copper.lc1 & 0x1F0000) | (v & 0xFFFE); break;
    case 0x084: c->copper.lc2 = (c->copper.lc2 & 0xFFFF) | (uint32_t)(v & 0x1F) << 16; break;
    case 0x086: c->copper.lc2 = (c->copper.lc2 & 0x1F0000) | (v & 0xFFFE); break;
    case R_COPJMP1: copper_jump(a, 1); break;
    case R_COPJMP2: copper_jump(a, 2); break;
    case R_DIWSTRT:
    case R_DIWSTOP: c->diwhigh_valid = 0; display_update_diw(c); break;
    case R_DIWHIGH: c->diwhigh_valid = 1; display_update_diw(c); break;
    case R_INTENA: c->intena = setclr(c->intena, v); amiga_update_irq(a); break;
    case R_INTREQ: c->intreq = setclr(c->intreq, v) & 0x3FFF; amiga_update_irq(a); break;
    case R_ADKCON: c->adkcon = setclr(c->adkcon, v); break;
    case R_VPOSW:  c->lof = v & 0x8000; break;
    case R_JOYTEST:                           /* sets bits 7-2 of all four counters */
        c->joy0y = c->joy1y = (uint8_t)((c->joy0y & 3) | ((v >> 8) & 0xFC));
        c->joy0x = c->joy1x = (uint8_t)((c->joy0x & 3) | (v & 0xFC));
        break;
    default: break;
    }
}

void custom_raise(struct amiga *a, uint16_t bits)
{
    a->custom.intreq = (uint16_t)((a->custom.intreq | bits) & 0x3FFF);
}

int custom_irq_level(const custom_t *c)
{
    static const uint8_t level_of_bit[14] = {1,1,1,2,3,3,3,4,4,4,4,5,5,6};
    if (!(c->intena & INT_INTEN)) return 0;
    uint16_t active = c->intena & c->intreq & 0x3FFF;
    for (int bit = 13; bit >= 0; bit--)
        if (active & (1u << bit)) return level_of_bit[bit];
    return 0;
}
