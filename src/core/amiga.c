#include "amiga.h"

void amiga_init(amiga_t *a, uint8_t *chip_ram, const uint8_t *rom, uint32_t rom_size)
{
    *a = (amiga_t){0};
    a->chip_ram = chip_ram;
    a->rom = rom;
    a->rom_size = rom_size;
    amiga_reset(a);
}

void amiga_reset(amiga_t *a)
{
    custom_reset(a);
    cia_reset(&a->cia_a);
    cia_reset(&a->cia_b);
    gayle_reset(&a->gayle);
    a->eclock_accum = 0;
}

/* With DDRA bit 0 clear, /OVL floats high through its pull-up, so the ROM
 * appears at $0 after reset until Kickstart drives PA0 low. */
bool amiga_overlay(const amiga_t *a)
{
    return cia_port_a(&a->cia_a) & 1;
}

static void update_cia_irqs(amiga_t *a)
{
    if (cia_irq(&a->cia_a)) custom_raise(a, INT_PORTS);
    if (cia_irq(&a->cia_b)) custom_raise(a, INT_EXTER);
}

void amiga_run_line(amiga_t *a)
{
    custom_t *c = &a->custom;
    uint32_t cycles = PAL_CCKS_PER_LINE * CPU_CYCLES_PER_CCK;

    /* TODO: the CPU core runs here, interleaved with chipset DMA slots. */
    a->cpu_cycles += cycles;

    /* E clock = CPU clock / 20 on a 14 MHz A1200. */
    a->eclock_accum += cycles;
    uint32_t e = a->eclock_accum / 20;
    a->eclock_accum -= e * 20;
    cia_tick(&a->cia_a, e);
    cia_tick(&a->cia_b, e);

    cia_tod_pulse(&a->cia_b);                 /* CIA-B TOD counts hsync */

    c->hpos = 0;
    if (++c->vpos >= PAL_LINES_PER_FRAME) {
        c->vpos = 0;
        c->frame++;
        custom_raise(a, INT_VERTB);
        cia_tod_pulse(&a->cia_a);             /* CIA-A TOD counts vsync */
    }
    update_cia_irqs(a);
}

void amiga_run_frame(amiga_t *a)
{
    for (uint32_t i = 0; i < PAL_LINES_PER_FRAME; i++) amiga_run_line(a);
}

int amiga_irq_level(const amiga_t *a)
{
    return custom_irq_level(&a->custom);
}
