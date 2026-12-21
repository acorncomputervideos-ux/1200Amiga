/*
 * cia.h - MOS 8520 Complex Interface Adapter.
 *
 * Implemented: ports with data-direction registers, timers A and B
 * (one-shot / continuous, force load), the 24-bit TOD counter with alarm,
 * and the interrupt control register.
 * Serial port: input only (cia_serial_in, for the keyboard).
 * Not yet: serial output, timer B counting timer A underflows.
 */
#ifndef CIA_H
#define CIA_H

#include <stdbool.h>
#include <stdint.h>

enum {
    CIA_PRA, CIA_PRB, CIA_DDRA, CIA_DDRB,
    CIA_TALO, CIA_TAHI, CIA_TBLO, CIA_TBHI,
    CIA_TODLO, CIA_TODMID, CIA_TODHI, CIA_UNUSED,
    CIA_SDR, CIA_ICR, CIA_CRA, CIA_CRB
};

#define CIA_ICR_TA    0x01
#define CIA_ICR_TB    0x02
#define CIA_ICR_ALARM 0x04
#define CIA_ICR_SP    0x08
#define CIA_ICR_FLG   0x10
#define CIA_ICR_IR    0x80

typedef struct cia {
    uint8_t  pra, prb, ddra, ddrb;
    uint8_t  in_a, in_b;          /* levels driven onto input pins        */
    uint16_t ta, tb;              /* counters                             */
    uint16_t ta_latch, tb_latch;
    uint8_t  cra, crb;
    uint8_t  icr_data, icr_mask;
    uint32_t tod, tod_alarm, tod_latch;
    bool     tod_latched, tod_running;
    uint8_t  sdr;
} cia_t;

void    cia_reset(cia_t *c);
uint8_t cia_read(cia_t *c, int reg);
void    cia_write(cia_t *c, int reg, uint8_t v);
/* Advance timers by n E-clock ticks. */
void    cia_tick(cia_t *c, uint32_t n);
/* One TOD pulse (vsync for CIA-A, hsync for CIA-B). */
void    cia_tod_pulse(cia_t *c);
/* A falling edge on the FLAG input (CIA-B: the floppy index pulse). */
void    cia_flag(cia_t *c);
/* A byte shifted in through SP/CNT (input mode): loads SDR, raises SP. */
void    cia_serial_in(cia_t *c, uint8_t byte);
/* True while the CIA is asserting /IRQ. */
bool    cia_irq(const cia_t *c);
/* Effective pin levels on port A/B (outputs where DDR=1, inputs elsewhere). */
uint8_t cia_port_a(const cia_t *c);
uint8_t cia_port_b(const cia_t *c);

#endif
