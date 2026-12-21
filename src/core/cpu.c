/*
 * cpu.c - connects Musashi to the A1200 bus.
 */
#include "cpu.h"

#include "amiga.h"
#include "memory.h"
#include "m68k.h"

static struct amiga *bus;

/* Musashi's memory callbacks. Addresses are already masked to 24 bits
 * for the 68EC020. */
unsigned int m68k_read_memory_8(unsigned int a)  { return bus_read8(bus, a); }
unsigned int m68k_read_memory_16(unsigned int a) { return bus_read16(bus, a); }
unsigned int m68k_read_memory_32(unsigned int a) { return bus_read32(bus, a); }
void m68k_write_memory_8(unsigned int a, unsigned int v)  { bus_write8(bus, a, (uint8_t)v); }
void m68k_write_memory_16(unsigned int a, unsigned int v) { bus_write16(bus, a, (uint16_t)v); }
void m68k_write_memory_32(unsigned int a, unsigned int v) { bus_write32(bus, a, v); }

/* Disassembler callbacks (m68kdasm.c), used for tracing. */
unsigned int m68k_read_disassembler_8(unsigned int a)  { return bus_read8(bus, a); }
unsigned int m68k_read_disassembler_16(unsigned int a) { return bus_read16(bus, a); }
unsigned int m68k_read_disassembler_32(unsigned int a) { return bus_read32(bus, a); }

/* The RESET instruction pulses the reset line of everything but the CPU:
 * the CIAs come back with /OVL high, so the ROM reappears at $0. */
void cpu_reset_instruction(void)
{
    amiga_reset_chips(bus);
}

void cpu_attach(struct amiga *a)
{
    static int initialised;
    bus = a;
    if (!initialised) {
        m68k_init();
        initialised = 1;
    }
    m68k_set_cpu_type(M68K_CPU_TYPE_68EC020);
}

void cpu_reset(void)            { m68k_pulse_reset(); }
int  cpu_execute(int cycles)    { return m68k_execute(cycles); }
void cpu_set_irq(int level)     { m68k_set_irq((unsigned)level); }
void cpu_end_timeslice(void)    { m68k_end_timeslice(); }
int  cpu_cycles_run(void)       { return m68k_cycles_run(); }
uint32_t cpu_pc(void)           { return m68k_get_reg(0, M68K_REG_PC); }
uint32_t cpu_sr(void)           { return m68k_get_reg(0, M68K_REG_SR); }
uint32_t cpu_reg(int n)         { return m68k_get_reg(0, (m68k_register_t)(M68K_REG_D0 + n)); }
