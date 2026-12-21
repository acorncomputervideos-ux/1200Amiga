#include "cia.h"

void cia_reset(cia_t *c)
{
    *c = (cia_t){0};
    c->in_a = c->in_b = 0xFF;         /* pull-ups: inputs idle high       */
    c->ta = c->tb = 0xFFFF;
    c->ta_latch = c->tb_latch = 0xFFFF;
    c->tod_running = true;
}

uint8_t cia_port_a(const cia_t *c) { return (uint8_t)((c->pra & c->ddra) | (c->in_a & ~c->ddra)); }
uint8_t cia_port_b(const cia_t *c) { return (uint8_t)((c->prb & c->ddrb) | (c->in_b & ~c->ddrb)); }

bool cia_irq(const cia_t *c) { return (c->icr_data & c->icr_mask & 0x1F) != 0; }

static void tod_check_alarm(cia_t *c)
{
    if (c->tod == c->tod_alarm) c->icr_data |= CIA_ICR_ALARM;
}

uint8_t cia_read(cia_t *c, int reg)
{
    switch (reg & 0xF) {
    case CIA_PRA:  return cia_port_a(c);
    case CIA_PRB:  return cia_port_b(c);
    case CIA_DDRA: return c->ddra;
    case CIA_DDRB: return c->ddrb;
    case CIA_TALO: return (uint8_t)c->ta;
    case CIA_TAHI: return (uint8_t)(c->ta >> 8);
    case CIA_TBLO: return (uint8_t)c->tb;
    case CIA_TBHI: return (uint8_t)(c->tb >> 8);
    /* Reading the high byte latches the TOD until the low byte is read. */
    case CIA_TODHI:
        c->tod_latch = c->tod; c->tod_latched = true;
        return (uint8_t)(c->tod >> 16);
    case CIA_TODMID:
        return (uint8_t)((c->tod_latched ? c->tod_latch : c->tod) >> 8);
    case CIA_TODLO: {
        uint8_t v = (uint8_t)(c->tod_latched ? c->tod_latch : c->tod);
        c->tod_latched = false;
        return v;
    }
    case CIA_SDR:  return c->sdr;
    case CIA_ICR: {                   /* reading acknowledges everything */
        uint8_t v = c->icr_data | (cia_irq(c) ? CIA_ICR_IR : 0);
        c->icr_data = 0;
        return v;
    }
    case CIA_CRA:  return c->cra;
    case CIA_CRB:  return c->crb;
    default:       return 0xFF;
    }
}

void cia_write(cia_t *c, int reg, uint8_t v)
{
    switch (reg & 0xF) {
    case CIA_PRA:  c->pra = v; break;
    case CIA_PRB:  c->prb = v; break;
    case CIA_DDRA: c->ddra = v; break;
    case CIA_DDRB: c->ddrb = v; break;
    case CIA_TALO: c->ta_latch = (uint16_t)((c->ta_latch & 0xFF00) | v); break;
    case CIA_TAHI:
        c->ta_latch = (uint16_t)((c->ta_latch & 0x00FF) | v << 8);
        /* Loading the high byte of a stopped timer reloads it; in one-shot
         * mode it also starts it. */
        if (!(c->cra & 1)) c->ta = c->ta_latch;
        if (c->cra & 0x08) { c->ta = c->ta_latch; c->cra |= 1; }
        break;
    case CIA_TBLO: c->tb_latch = (uint16_t)((c->tb_latch & 0xFF00) | v); break;
    case CIA_TBHI:
        c->tb_latch = (uint16_t)((c->tb_latch & 0x00FF) | v << 8);
        if (!(c->crb & 1)) c->tb = c->tb_latch;
        if (c->crb & 0x08) { c->tb = c->tb_latch; c->crb |= 1; }
        break;
    /* TOD writes go to the alarm when CRB bit 7 is set. Writing the high
     * byte stops the clock; writing the low byte restarts it. */
    case CIA_TODHI:
        if (c->crb & 0x80) c->tod_alarm = (c->tod_alarm & 0x00FFFF) | (uint32_t)v << 16;
        else { c->tod = (c->tod & 0x00FFFF) | (uint32_t)v << 16; c->tod_running = false; }
        break;
    case CIA_TODMID:
        if (c->crb & 0x80) c->tod_alarm = (c->tod_alarm & 0xFF00FF) | (uint32_t)v << 8;
        else c->tod = (c->tod & 0xFF00FF) | (uint32_t)v << 8;
        break;
    case CIA_TODLO:
        if (c->crb & 0x80) c->tod_alarm = (c->tod_alarm & 0xFFFF00) | v;
        else { c->tod = (c->tod & 0xFFFF00) | v; c->tod_running = true; }
        tod_check_alarm(c);
        break;
    case CIA_SDR:  c->sdr = v; break;
    case CIA_ICR:                     /* bit 7: 1 = set mask bits, 0 = clear */
        if (v & 0x80) c->icr_mask |= v & 0x1F;
        else          c->icr_mask &= (uint8_t)~(v & 0x1F);
        break;
    case CIA_CRA:
        if (v & 0x10) c->ta = c->ta_latch;  /* force load (strobe) */
        c->cra = v & (uint8_t)~0x10;
        break;
    case CIA_CRB:
        if (v & 0x10) c->tb = c->tb_latch;
        c->crb = v & (uint8_t)~0x10;
        break;
    }
}

/* Count one timer down by n ticks; returns the number of underflows. */
static uint32_t timer_run(uint16_t *t, uint16_t latch, uint8_t *cr, uint32_t n)
{
    uint32_t under = 0;
    while (n) {
        if ((uint32_t)*t >= n) { *t = (uint16_t)(*t - n); break; }
        n -= (uint32_t)*t + 1;        /* reach 0, then underflow on next tick */
        under++;
        *t = latch;
        if (*cr & 0x08) { *cr &= (uint8_t)~1; break; }   /* one-shot: stop */
    }
    return under;
}

void cia_tick(cia_t *c, uint32_t n)
{
    /* CRx bit 5 (INMODE) set means "count CNT pulses" for A, or a timer-A
     * mode for B; neither source is emulated yet, so those timers hold. */
    if ((c->cra & 0x01) && !(c->cra & 0x20) &&
        timer_run(&c->ta, c->ta_latch, &c->cra, n))
        c->icr_data |= CIA_ICR_TA;
    if ((c->crb & 0x01) && !(c->crb & 0x60) &&
        timer_run(&c->tb, c->tb_latch, &c->crb, n))
        c->icr_data |= CIA_ICR_TB;
}

void cia_tod_pulse(cia_t *c)
{
    if (!c->tod_running) return;
    c->tod = (c->tod + 1) & 0xFFFFFF;
    tod_check_alarm(c);
}

void cia_flag(cia_t *c)
{
    c->icr_data |= CIA_ICR_FLG;
}

void cia_serial_in(cia_t *c, uint8_t byte)
{
    if (c->cra & 0x40) return;        /* port is driving the line: nothing arrives */
    c->sdr = byte;
    c->icr_data |= CIA_ICR_SP;
}
