#include "custom.h"

#include "amiga.h"

void custom_reset(struct amiga *a)
{
    custom_t *c = &a->custom;
    *c = (custom_t){0};
    c->lof = 0x8000;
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
    case R_DMACONR: return c->dmacon;
    case R_VPOSR:
        return (uint16_t)(c->lof | ALICE_ID_PAL << 8 | ((c->vpos >> 8) & 7));
    case R_VHPOSR:
        return (uint16_t)((c->vpos & 0xFF) << 8 | (c->hpos & 0xFF));
    case R_JOY0DAT:
    case R_JOY1DAT: return 0;
    case R_ADKCONR: return c->adkcon;
    case R_POTGOR:  return 0xFF00;    /* right mouse/fire buttons released */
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
    switch (reg) {
    case R_DMACON: c->dmacon = setclr(c->dmacon, v) & 0x07FF; break;
    case R_INTENA: c->intena = setclr(c->intena, v); amiga_update_irq(a); break;
    case R_INTREQ: c->intreq = setclr(c->intreq, v) & 0x3FFF; amiga_update_irq(a); break;
    case R_ADKCON: c->adkcon = setclr(c->adkcon, v); break;
    case R_VPOSW:  c->lof = v & 0x8000; break;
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
