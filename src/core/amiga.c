#include "amiga.h"

#include "cpu.h"

void amiga_init(amiga_t *a, uint8_t *chip_ram, const uint8_t *rom, uint32_t rom_size)
{
    *a = (amiga_t){0};
    a->chip_ram = chip_ram;
    a->rom = rom;
    a->rom_size = rom_size;
    floppy_reset(&a->df0);             /* the drive keeps its head and disk over a RESET */
    keyboard_init(&a->kbd);            /* so does the keyboard                           */
    amiga_reset_chips(a);
}

void amiga_insert_disk(amiga_t *a, uint8_t *adf, bool write_protected)
{
    if (adf) floppy_insert(&a->df0, adf, write_protected);
    else floppy_eject(&a->df0);
}

void amiga_set_ext_rom(amiga_t *a, const uint8_t *rom, uint32_t size)
{
    a->ext_rom = rom;
    a->ext_rom_size = size;
}

void amiga_reset_chips(amiga_t *a)
{
    custom_reset(a);
    cia_reset(&a->cia_a);
    cia_reset(&a->cia_b);
    gayle_reset(&a->gayle);
    disk_reset(a);
    audio_reset(a);
    floppy_control(&a->df0, 0xFF);     /* CIA-B port B floats high: drive deselected */
    a->eclock_accum = 0;
    amiga_update_irq(a);
}

void amiga_reset(amiga_t *a)
{
    amiga_reset_chips(a);
    a->cpu_carry = 0;
    if (a->cpu_enabled) cpu_reset();
}

void amiga_start_cpu(amiga_t *a)
{
    cpu_attach(a);
    a->cpu_enabled = true;
    amiga_reset(a);
}

void amiga_update_irq(amiga_t *a)
{
    int level = custom_irq_level(&a->custom);
    if (level == a->irq_level) return;
    a->irq_level = level;
    if (a->cpu_enabled) {
        cpu_set_irq(level);
        cpu_end_timeslice();
    }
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

    if (c->vpos == 0) copper_jump(a, 1);      /* vertical blank restarts COP1 */
    copper_run_line(a);

    /* The CPU gets one line's worth of cycles (less any overrun from the
     * last line). Chipset DMA does not steal cycles from it yet. */
    if (a->cpu_enabled) {
        int32_t budget = (int32_t)cycles + a->cpu_carry;
        a->line_cycles = -a->cpu_carry;          /* overrun counts as already done */
        while (budget > 0) {
            a->in_cpu = true;
            int used = cpu_execute(budget);
            a->in_cpu = false;
            budget -= used;
            a->line_cycles += used;
        }
        a->cpu_carry = budget;
    }
    a->cpu_cycles += cycles;

    /* E clock = CPU clock / 20 on a 14 MHz A1200. */
    a->eclock_accum += cycles;
    uint32_t e = a->eclock_accum / 20;
    a->eclock_accum -= e * 20;
    cia_tick(&a->cia_a, e);
    cia_tick(&a->cia_b, e);

    disk_run_line(a);
    audio_run_line(a);
    keyboard_run_line(a);
    sprite_dma_line(a);
    display_line(a);
    cia_tod_pulse(&a->cia_b);                 /* CIA-B TOD counts hsync */

    c->hpos = 0;
    if (++c->vpos >= PAL_LINES_PER_FRAME) {
        c->vpos = 0;
        c->frame++;
        custom_raise(a, INT_VERTB);
        cia_tod_pulse(&a->cia_a);             /* CIA-A TOD counts vsync */
    }
    update_cia_irqs(a);
    amiga_update_irq(a);
    if (a->kbd.reset_request) {               /* Ctrl-Amiga-Amiga */
        keyboard_init(&a->kbd);               /* the keyboard restarts too */
        amiga_reset(a);
    }
}

void amiga_run_frame(amiga_t *a)
{
    for (uint32_t i = 0; i < PAL_LINES_PER_FRAME; i++) amiga_run_line(a);
}

uint16_t amiga_hpos(const amiga_t *a)
{
    if (!a->in_cpu) return a->custom.hpos;
    int32_t done = a->line_cycles + cpu_cycles_run();
    if (done < 0) done = 0;
    uint32_t h = (uint32_t)done / CPU_CYCLES_PER_CCK;
    return (uint16_t)(h < PAL_CCKS_PER_LINE ? h : PAL_CCKS_PER_LINE - 1);
}

int amiga_irq_level(const amiga_t *a)
{
    return custom_irq_level(&a->custom);
}

void amiga_mouse_move(amiga_t *a, int dx, int dy)
{
    a->custom.joy0x = (uint8_t)(a->custom.joy0x + dx);
    a->custom.joy0y = (uint8_t)(a->custom.joy0y + dy);
}
