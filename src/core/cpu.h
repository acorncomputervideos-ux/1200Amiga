/*
 * cpu.h - the A1200's 68EC020, provided by Musashi (third_party/musashi).
 * Musashi keeps its state in globals, so there is one CPU per program.
 */
#ifndef CPU_H
#define CPU_H

#include <stdint.h>

struct amiga;

void     cpu_attach(struct amiga *a);   /* route memory accesses to this machine */
void     cpu_reset(void);               /* reset: reads SSP/PC from $0/$4         */
int      cpu_execute(int cycles);       /* returns cycles actually used           */
void     cpu_set_irq(int level);        /* IPL from Paula, 0-6                    */
void     cpu_end_timeslice(void);       /* make cpu_execute return early          */
int      cpu_cycles_run(void);          /* cycles used so far in cpu_execute      */
uint32_t cpu_pc(void);
uint32_t cpu_sr(void);
uint32_t cpu_reg(int n);                /* 0-7 = D0-D7, 8-15 = A0-A7              */

#endif
