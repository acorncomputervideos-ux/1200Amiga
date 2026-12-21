/*
 * memory.c - A1200 address decoding (64 KB banks over a 16 MB space).
 *
 *   $000000-$1FFFFF  chip RAM (2 MB); ROM overlays $000000-$07FFFF while /OVL is high
 *   $600000-$A5FFFF  PCMCIA (not yet emulated: reads as unmapped)
 *   $BFD000/$BFE001  CIA-B (even bytes) / CIA-A (odd bytes)
 *   $DA0000-$DAFFFF  Gayle IDE        $DE0000-$DEFFFF  Gayle ID/control
 *   $DFF000-$DFF1FF  custom chips (Alice, Lisa, Paula)
 *   $E00000-$E7FFFF  extended ROM, if one is loaded (AROS; UAE does the same)
 *   $F80000-$FFFFFF  Kickstart ROM (a 256 KB ROM is mirrored twice)
 */
#include "memory.h"

#include "amiga.h"
#include "../lib/kprintf.h"

enum bank { B_UNMAPPED, B_CHIP, B_CIA, B_GAYLE, B_CUSTOM, B_ROM, B_EXT_ROM };

static enum bank bank_of(const struct amiga *a, uint32_t addr)
{
    uint32_t b = (addr & ADDR_MASK) >> 16;
    if (b >= 0xE0 && b < 0xE8 && a->ext_rom) return B_EXT_ROM;
    if (b < 0x20) return B_CHIP;
    if (b == 0xBF) return B_CIA;
    if (b == 0xDA || b == 0xDE) return B_GAYLE;
    if (b == 0xDF) return B_CUSTOM;
    if (b >= 0xF8) return B_ROM;
    return B_UNMAPPED;
}

static uint8_t rom_byte(const struct amiga *a, uint32_t addr)
{
    if (!a->rom || a->rom_size == 0) return 0xFF;
    return a->rom[addr % a->rom_size];
}

static void note_unmapped(struct amiga *a, uint32_t addr, int write)
{
    uint32_t *n = write ? &a->unmapped_writes : &a->unmapped_reads;
    a->last_unmapped = addr & ADDR_MASK;
    if (*n < 8)
        kprintf("bus: unmapped %s at $%06x\n", write ? "write" : "read", addr & ADDR_MASK);
    (*n)++;
}

/* --- CIA decoding: A12 low selects CIA-A (odd byte), A13 low CIA-B (even). */
static uint8_t cia_bus_read(struct amiga *a, uint32_t addr)
{
    int reg = (addr >> 8) & 0xF;
    /* Drive status lines (PA2-PA5) come from DF0; PA6/PA7 are the fire
     * buttons, active low. */
    uint8_t fire = (uint8_t)((a->buttons & AMIGA_BTN_LMB ? 0x40 : 0) |
                             (a->buttons & AMIGA_BTN_FIRE2 ? 0x80 : 0));
    a->cia_a.in_a = (uint8_t)(floppy_status(&a->df0) & ~fire);
    if ((addr & 1) && !(addr & 0x1000)) return cia_read(&a->cia_a, reg);
    if (!(addr & 1) && !(addr & 0x2000)) return cia_read(&a->cia_b, reg);
    return 0xFF;
}

static void cia_bus_write(struct amiga *a, uint32_t addr, uint8_t v)
{
    int reg = (addr >> 8) & 0xF;
    if ((addr & 1) && !(addr & 0x1000)) {
        uint8_t cra = a->cia_a.cra;
        cia_write(&a->cia_a, reg, v);
        if (reg == CIA_CRA) keyboard_cra_written(a, cra, a->cia_a.cra);
    }
    else if (!(addr & 1) && !(addr & 0x2000)) {
        cia_write(&a->cia_b, reg, v);
        if (reg == CIA_PRB || reg == CIA_DDRB) floppy_control(&a->df0, cia_port_b(&a->cia_b));
    }
}

uint8_t bus_read8(struct amiga *a, uint32_t addr)
{
    addr &= ADDR_MASK;
    switch (bank_of(a, addr)) {
    case B_CHIP:
        if (addr < ROM_SIZE_MAX && amiga_overlay(a)) return rom_byte(a, addr);
        return a->chip_ram[addr];
    case B_ROM:    return rom_byte(a, addr - ROM_BASE);
    case B_EXT_ROM: return a->ext_rom[(addr - EXT_ROM_BASE) % a->ext_rom_size];
    case B_CIA:    return cia_bus_read(a, addr);
    case B_GAYLE:  return gayle_read8(&a->gayle, addr);
    case B_CUSTOM: {
        uint16_t w = custom_read(a, addr & 0x1FE);
        return (addr & 1) ? (uint8_t)w : (uint8_t)(w >> 8);
    }
    default:
        note_unmapped(a, addr, 0);
        return 0;
    }
}

uint16_t bus_read16(struct amiga *a, uint32_t addr)
{
    addr &= ADDR_MASK;
    switch (bank_of(a, addr)) {
    case B_CUSTOM: return custom_read(a, addr & 0x1FE);
    case B_CHIP:
        if (!(addr < ROM_SIZE_MAX && amiga_overlay(a)) && addr + 1 < CHIP_RAM_SIZE)
            return (uint16_t)(a->chip_ram[addr] << 8 | a->chip_ram[addr + 1]);
        /* fall through */
    default:
        return (uint16_t)(bus_read8(a, addr) << 8 | bus_read8(a, addr + 1));
    }
}

uint32_t bus_read32(struct amiga *a, uint32_t addr)
{
    return (uint32_t)bus_read16(a, addr) << 16 | bus_read16(a, addr + 2);
}

void bus_write8(struct amiga *a, uint32_t addr, uint8_t v)
{
    addr &= ADDR_MASK;
    switch (bank_of(a, addr)) {
    case B_CHIP:   a->chip_ram[addr] = v; break;   /* writes ignore the overlay */
    case B_ROM:
    case B_EXT_ROM: break;                         /* ROM is read-only          */
    case B_CIA:    cia_bus_write(a, addr, v); break;
    case B_GAYLE:  gayle_write8(&a->gayle, addr, v); break;
    /* A byte write to a custom register drives the byte on both halves. */
    case B_CUSTOM: custom_write(a, addr & 0x1FE, (uint16_t)(v << 8 | v)); break;
    default:       note_unmapped(a, addr, 1); break;
    }
}

void bus_write16(struct amiga *a, uint32_t addr, uint16_t v)
{
    addr &= ADDR_MASK;
    if (bank_of(a, addr) == B_CUSTOM) {
        custom_write(a, addr & 0x1FE, v);
        return;
    }
    bus_write8(a, addr, (uint8_t)(v >> 8));
    bus_write8(a, addr + 1, (uint8_t)v);
}

void bus_write32(struct amiga *a, uint32_t addr, uint32_t v)
{
    bus_write16(a, addr, (uint16_t)(v >> 16));
    bus_write16(a, addr + 2, (uint16_t)v);
}
