/* test_core.c - host-side unit tests for the emulator core. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/core/amiga.h"
#include "../src/core/cpu.h"
#include "../src/core/memory.h"
#include "../src/core/rom.h"

void plat_putc(char c) { (void)c; }   /* silence core logging in tests */

static int failures, total;
#define CHECK(cond) do { total++; if (!(cond)) { failures++; \
    printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static uint8_t chip[CHIP_RAM_SIZE];
static uint8_t rom[512 * 1024];

#include "rom/testrom.inc"

/* Kickstart keeps its checksum at size-24; choose it so the sum is ~0. */
static void fix_checksum(void)
{
    uint32_t sum = rom_checksum(rom, sizeof rom);
    uint32_t fix = ~sum;
    size_t at = sizeof rom - 24;
    rom[at] = fix >> 24; rom[at+1] = fix >> 16; rom[at+2] = fix >> 8; rom[at+3] = fix;
}

/* A synthetic ROM: reset vectors, a version, and a fixed-up checksum. */
static void make_rom(uint16_t ver, uint16_t rev)
{
    memset(rom, 0, sizeof rom);
    const uint8_t hdr[16] = {0x11,0x14,0x4E,0xF9, 0x00,0xF8,0x00,0xD2,
                             0,0,0xFF,0xFF, (uint8_t)(ver>>8),(uint8_t)ver,
                             (uint8_t)(rev>>8),(uint8_t)rev};
    memcpy(rom, hdr, sizeof hdr);
    fix_checksum();
}

static uint32_t chip32(uint32_t addr)
{
    return (uint32_t)chip[addr] << 24 | chip[addr+1] << 16 | chip[addr+2] << 8 | chip[addr+3];
}

/* Runs tests/rom/testrom.s on the 68EC020 for one emulated second. */
static void test_cpu(amiga_t *a)
{
    memset(rom, 0, sizeof rom);
    memcpy(rom, testrom, sizeof testrom);
    fix_checksum();
    memset(chip, 0, sizeof chip);
    amiga_init(a, chip, rom, sizeof rom);
    amiga_start_cpu(a);
    CHECK(cpu_pc() == 0xF80010);                  /* reset PC via the overlay */

    for (int i = 0; i < 50; i++) amiga_run_frame(a);

    CHECK(chip32(0x1010) == 0xC0DE);             /* overlay + RESET behaved */
    CHECK(chip32(0x100C) == 1);                  /* FPU op trapped: no FPU  */
    uint32_t vbl = chip32(0x1000), cia = chip32(0x1004), loops = chip32(0x1008);
    printf("  cpu: %u VERTB, %u CIA-A timer interrupts, %u loop iterations in 1 s\n",
           vbl, cia, loops);
    CHECK(vbl >= 49 && vbl <= 50);               /* 50 Hz                   */
    CHECK(cia >= 98 && cia <= 101);              /* ~709379 / 7094 = 100 Hz */
    CHECK(loops > 100000);
    CHECK(a->custom.regs[0x180 >> 1] == (uint16_t)vbl);   /* COLOR00 */
    CHECK((cpu_sr() & 0x0700) == 0);             /* back at mask 0          */
}

static void test_rom(void)
{
    rom_info_t info;
    make_rom(40, 68);
    CHECK(rom_check(rom, sizeof rom, &info) == ROM_OK);
    CHECK(info.version == 40 && info.revision == 68);
    CHECK(info.initial_pc == 0x00F800D2);
    CHECK(strcmp(info.name, "Kickstart 3.1 (40.68)") == 0);
    CHECK(rom_check(rom, 1000, NULL) == ROM_BAD_SIZE);
    rom[100] ^= 1;
    CHECK(rom_check(rom, sizeof rom, NULL) == ROM_BAD_CHECKSUM);
    rom[100] ^= 1;
    uint8_t enc[16] = "AMIROMTYPE1";
    CHECK(rom_check(enc, sizeof enc, NULL) == ROM_ENCRYPTED);
}

static void test_bus(amiga_t *a)
{
    /* Overlay is on after reset: $0 shows the ROM. */
    CHECK(amiga_overlay(a));
    CHECK(bus_read32(a, 0) == 0x11144EF9);
    CHECK(bus_read32(a, 0xF80004) == 0x00F800D2);
    CHECK(bus_read32(a, 0x1000000 + 0xF80004) == 0x00F800D2);   /* 24-bit wrap */

    /* Writes reach chip RAM even under the overlay. */
    bus_write32(a, 0x100, 0xCAFEBABE);
    CHECK(chip[0x100] == 0xCA && chip[0x103] == 0xBE);

    /* Drop the overlay the way Kickstart does. */
    bus_write8(a, 0xBFE201, 0x03);
    bus_write8(a, 0xBFE001, 0x00);
    CHECK(!amiga_overlay(a));
    CHECK(bus_read32(a, 0x100) == 0xCAFEBABE);
    CHECK(bus_read16(a, 0x102) == 0xBABE);
    CHECK(bus_read8(a, 0x101) == 0xFE);

    /* ROM is read-only. */
    bus_write32(a, 0xF80000, 0);
    CHECK(bus_read32(a, 0xF80000) == 0x11144EF9);

    /* CIA-B lives on even addresses. */
    bus_write8(a, 0xBFD300, 0xFF);        /* DDRB of CIA-B (reg 3)  */
    CHECK(a->cia_b.ddrb == 0xFF);
    CHECK(a->cia_a.ddrb == 0);
}

static void test_custom(amiga_t *a)
{
    CHECK(((bus_read16(a, 0xDFF004) >> 8) & 0x7F) == ALICE_ID_PAL);
    CHECK(bus_read16(a, 0xDFF07C) == LISA_ID);

    bus_write16(a, 0xDFF096, 0x8000 | 0x0280);   /* DMACON set */
    CHECK(bus_read16(a, 0xDFF002) == 0x0280);
    bus_write16(a, 0xDFF096, 0x0080);            /* clear one bit */
    CHECK(bus_read16(a, 0xDFF002) == 0x0200);

    /* Interrupt levels follow INTENA & INTREQ and the master enable. */
    bus_write16(a, 0xDFF09C, 0x8000 | INT_VERTB);
    CHECK(amiga_irq_level(a) == 0);
    bus_write16(a, 0xDFF09A, 0x8000 | INT_VERTB);
    CHECK(amiga_irq_level(a) == 0);
    bus_write16(a, 0xDFF09A, 0x8000 | INT_INTEN);
    CHECK(amiga_irq_level(a) == 3);
    bus_write16(a, 0xDFF09A, 0x8000 | INT_EXTER);
    bus_write16(a, 0xDFF09C, 0x8000 | INT_EXTER);
    CHECK(amiga_irq_level(a) == 6);
    bus_write16(a, 0xDFF09C, 0x7FFF);            /* clear all requests */
    CHECK(amiga_irq_level(a) == 0);
}

static void test_cia(amiga_t *a)
{
    cia_t *c = &a->cia_a;
    /* Timer A, continuous, period 100 ticks, interrupt enabled. */
    cia_write(c, CIA_ICR, 0x80 | CIA_ICR_TA);
    cia_write(c, CIA_TALO, 99);
    cia_write(c, CIA_TAHI, 0);
    cia_write(c, CIA_CRA, 0x11);                  /* start + force load */
    cia_tick(c, 99);
    CHECK(!cia_irq(c));
    cia_tick(c, 1);
    CHECK(cia_irq(c));
    uint8_t icr = cia_read(c, CIA_ICR);
    CHECK(icr == (CIA_ICR_IR | CIA_ICR_TA));
    CHECK(!cia_irq(c));                           /* read acknowledged it */
    cia_tick(c, 250);                             /* two more underflows */
    CHECK(cia_irq(c) && (c->cra & 1));

    /* One-shot stops after the first underflow. */
    cia_write(c, CIA_CRA, 0x19);
    cia_read(c, CIA_ICR);
    cia_tick(c, 1000);
    CHECK(!(c->cra & 1));

    /* TOD: high-byte read latches until low byte is read. */
    cia_reset(c);
    for (int i = 0; i < 0x1234; i++) cia_tod_pulse(c);
    CHECK(cia_read(c, CIA_TODHI) == 0x00);
    cia_tod_pulse(c);
    CHECK(cia_read(c, CIA_TODMID) == 0x12);
    CHECK(cia_read(c, CIA_TODLO) == 0x34);
    CHECK(cia_read(c, CIA_TODLO) == 0x35);
}

static void test_frame(amiga_t *a)
{
    amiga_reset(a);
    bus_write16(a, 0xDFF09A, 0x8000 | INT_INTEN | INT_VERTB | INT_PORTS);
    for (int i = 0; i < 50; i++) amiga_run_frame(a);
    CHECK(a->custom.frame == 50);
    CHECK(a->cia_a.tod == 50);
    CHECK(a->cia_b.tod == 50 * PAL_LINES_PER_FRAME);
    CHECK(amiga_irq_level(a) == 3);
    /* 1 s of PAL time is ~709379 E-clock ticks. */
    uint64_t e = a->cpu_cycles / 20;
    CHECK(e > 700000 && e < 720000);

    /* A CIA-A timer interrupt reaches the CPU as level 2. */
    bus_write16(a, 0xDFF09C, 0x7FFF);
    bus_write8(a, 0xBFED01, 0x80 | CIA_ICR_TA);      /* ICR mask */
    bus_write8(a, 0xBFE401, 0x10);                   /* TALO     */
    bus_write8(a, 0xBFE501, 0x00);                   /* TAHI     */
    bus_write8(a, 0xBFEE01, 0x11);                   /* CRA      */
    amiga_run_line(a);
    CHECK(amiga_irq_level(a) == 2);

    /* Gayle answers the ID probe with $D0, MSB first. */
    bus_write8(a, 0xDE1000, 0);
    uint8_t id = 0;
    for (int i = 0; i < 8; i++) id = (uint8_t)(id << 1 | (bus_read8(a, 0xDE1000) >> 7));
    CHECK(id == GAYLE_ID);
}

int main(void)
{
    static amiga_t a;
    test_rom();
    make_rom(40, 68);
    amiga_init(&a, chip, rom, sizeof rom);
    test_bus(&a);
    test_custom(&a);
    test_cia(&a);
    test_frame(&a);
    test_cpu(&a);
    printf("%d/%d checks passed\n", total - failures, total);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
