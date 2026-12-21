/* test_core.c - host-side unit tests for the emulator core. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/core/amiga.h"
#include "../src/core/cpu.h"
#include "../src/core/memory.h"
#include "../src/core/mfm.h"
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
    CHECK(chip[0x1017] > 200);                   /* beam H moves during a line */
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

    /* No IDE drive: the status register floats high (BSY and DRDY set). */
    CHECK(bus_read8(a, 0xDA201C) == 0xFF);
}

/* DF0 with no disk, driven through CIA-B port B and read on CIA-A port A. */
static void test_floppy(amiga_t *a)
{
    amiga_reset(a);
    bus_write8(a, 0xBFD300, 0xFF);                 /* CIA-B DDRB: all outputs */
    bus_write8(a, 0xBFD100, 0xFF);                 /* nothing selected        */
    CHECK((bus_read8(a, 0xBFE001) & 0x3C) == 0x3C);
    bus_write8(a, 0xBFD100, 0x77);                 /* /SEL0 and /MTR low      */
    uint8_t pra = bus_read8(a, 0xBFE001);
    CHECK(!(pra & 0x04));                          /* /CHNG: no disk          */
    CHECK(!(pra & 0x10));                          /* /TK0: head at track 0   */
    CHECK(!(pra & 0x20));                          /* /RDY: motor running     */
    bus_write8(a, 0xBFD100, 0x74);                 /* DIR=0 (inwards), /STEP low */
    bus_write8(a, 0xBFD100, 0x75);                 /* /STEP rises: one step in   */
    CHECK(a->df0.cylinder == 1 && (bus_read8(a, 0xBFE001) & 0x10));
    bus_write8(a, 0xBFD100, 0x76);                 /* DIR=1 (outwards), /STEP low */
    bus_write8(a, 0xBFD100, 0x77);
    CHECK(a->df0.cylinder == 0 && !(bus_read8(a, 0xBFE001) & 0x10));
}

static uint16_t chip16(uint32_t addr) { return (uint16_t)(chip[addr] << 8 | chip[addr + 1]); }
static void put16(uint32_t addr, uint16_t v) { chip[addr] = v >> 8; chip[addr + 1] = (uint8_t)v; }
static void wreg(amiga_t *a, uint32_t reg, uint16_t v) { bus_write16(a, 0xDFF000 + reg, v); }
static void wptr(amiga_t *a, uint32_t reg, uint32_t v) { wreg(a, reg, v >> 16); wreg(a, reg + 2, (uint16_t)v); }

static void blit_setup(amiga_t *a, uint16_t con0, uint16_t con1)
{
    wreg(a, 0x040, con0); wreg(a, 0x042, con1);
    wreg(a, 0x044, 0xFFFF); wreg(a, 0x046, 0xFFFF);
    for (uint32_t r = 0x060; r <= 0x066; r += 2) wreg(a, r, 0);
}

/* A line from the top-left of a 40-byte-wide plane, going right (x major)
 * and down, set up as in the Hardware Reference Manual. */
static void draw_line(amiga_t *a, uint32_t plane, int dmax, int dmin)
{
    int16_t apt = (int16_t)(4 * dmin - 2 * dmax);
    blit_setup(a, 0x0B00 | 0xCA, (uint16_t)(0x10 | 1 | (apt < 0 ? 0x40 : 0)));  /* SUD, LINE, SIGN */
    wreg(a, 0x074, 0x8000); wreg(a, 0x072, 0xFFFF);        /* brush, solid texture */
    wptr(a, 0x050, (uint32_t)(uint16_t)apt);
    wreg(a, 0x064, (uint16_t)(4 * (dmin - dmax)));
    wreg(a, 0x062, (uint16_t)(4 * dmin));
    wreg(a, 0x060, 40); wreg(a, 0x066, 40);
    wptr(a, 0x048, plane); wptr(a, 0x054, plane);
    wreg(a, 0x058, (uint16_t)((dmax + 1) << 6 | 2));
}

static void test_blitter(amiga_t *a)
{
    memset(chip, 0, sizeof chip);
    amiga_init(a, chip, rom, sizeof rom);

    /* Ascending copy, A shifted right by 4: $F00F0FF0 -> $0F00F0FF. */
    put16(0x2000, 0xF00F); put16(0x2002, 0x0FF0);
    blit_setup(a, 0x4000 | 0x0900 | 0xF0, 0);              /* ASH=4, USEA|USED, D=A */
    wptr(a, 0x050, 0x2000); wptr(a, 0x054, 0x3000);
    wreg(a, 0x058, 1 << 6 | 2);
    CHECK(chip16(0x3000) == 0x0F00 && chip16(0x3002) == 0xF0FF);
    CHECK(a->custom.intreq & INT_BLIT);
    CHECK(!(bus_read16(a, 0xDFF002) & DMA_BZERO));

    /* Descending copy, shifted left by 4: $F00F0FF0 -> $00F0FF00. */
    blit_setup(a, 0x4000 | 0x0900 | 0xF0, 0x0002);
    wptr(a, 0x050, 0x2002); wptr(a, 0x054, 0x3012);
    wreg(a, 0x058, 1 << 6 | 2);
    CHECK(chip16(0x3010) == 0x00F0 && chip16(0x3012) == 0xFF00);

    /* First/last word masks and the C channel: D = A ? B : C. */
    put16(0x2000, 0xFFFF); put16(0x2002, 0xFFFF);
    put16(0x2100, 0x1234); put16(0x2102, 0x5678);
    put16(0x2200, 0xAAAA); put16(0x2202, 0xAAAA);
    blit_setup(a, 0x0F00 | 0xCA, 0);
    wreg(a, 0x044, 0x00FF); wreg(a, 0x046, 0xFF00);
    wptr(a, 0x050, 0x2000); wptr(a, 0x04C, 0x2100); wptr(a, 0x048, 0x2200); wptr(a, 0x054, 0x3020);
    wreg(a, 0x058, 1 << 6 | 2);
    CHECK(chip16(0x3020) == 0xAA34 && chip16(0x3022) == 0x56AA);

    /* Inclusive and exclusive fill of the outline bits 4 and 11. */
    put16(0x2000, 0x0810);
    blit_setup(a, 0x0900 | 0xF0, 0x0002 | 0x0008);         /* DESC | IFE */
    wptr(a, 0x050, 0x2000); wptr(a, 0x054, 0x3030);
    wreg(a, 0x058, 1 << 6 | 1);
    CHECK(chip16(0x3030) == 0x0FF0);
    blit_setup(a, 0x0900 | 0xF0, 0x0002 | 0x0010);         /* DESC | EFE */
    wptr(a, 0x050, 0x2000); wptr(a, 0x054, 0x3032);
    wreg(a, 0x058, 1 << 6 | 1);
    CHECK(chip16(0x3032) == 0x07F0);

    /* A zero result sets BZERO. */
    blit_setup(a, 0x0100 | 0x00, 0);                       /* D = 0 */
    wptr(a, 0x054, 0x3040);
    wreg(a, 0x058, 1 << 6 | 1);
    CHECK(bus_read16(a, 0xDFF002) & DMA_BZERO);

    /* Lines: a 16-pixel horizontal line and an 8-pixel diagonal. */
    const uint32_t plane = 0x4000;
    memset(chip + plane, 0, 40 * 20);
    draw_line(a, plane, 15, 0);
    CHECK(chip16(plane) == 0xFFFF && chip16(plane + 2) == 0 && chip16(plane + 40) == 0);
    memset(chip + plane, 0, 40 * 20);
    draw_line(a, plane, 7, 7);
    int diag_ok = 1;
    for (int i = 0; i < 8; i++) diag_ok &= chip16(plane + i * 40) == (uint16_t)(0x8000 >> i);
    CHECK(diag_ok && chip16(plane + 8 * 40) == 0);
}

/* Copper colour split and a one-plane lores picture, checked in the framebuffer. */
static void test_display(amiga_t *a)
{
    static uint32_t fb[DISPLAY_W * DISPLAY_H];
    memset(chip, 0, sizeof chip);
    amiga_init(a, chip, rom, sizeof rom);
    a->framebuffer = fb;

    uint32_t cl = 0x5000, p = cl;
    #define COP(x, y) (put16(p, x), put16(p + 2, y), p += 4)
    COP(0x0180, 0x0F00);               /* COLOR00 red          */
    COP(0x0182, 0x0FFF);               /* COLOR01 white        */
    COP(0x0100, 0x1200);               /* BPLCON0: 1 plane     */
    COP(0x00E0, 0x0000); COP(0x00E2, 0x6000);   /* BPL1PT = $6000 */
    COP(0x6401, 0xFFFE);               /* WAIT line 100        */
    COP(0x0180, 0x00F0);               /* COLOR00 green        */
    COP(0xFFDF, 0xFFFE);               /* WAIT end of line 255 */
    COP(0x0A01, 0xFFFE);               /* WAIT line 256+10     */
    COP(0x0180, 0x000F);               /* COLOR00 blue         */
    COP(0xFFFF, 0xFFFE);
    #undef COP
    for (int i = 0; i < 256; i++) put16(0x6000 + (uint32_t)i * 40, 0xF000);   /* 4 pixels per line */

    wptr(a, 0x080, cl);
    wreg(a, R_DIWSTRT, 0x2C81); wreg(a, R_DIWSTOP, 0x2CC1);
    wreg(a, R_DDFSTRT, 0x0038); wreg(a, R_DDFSTOP, 0x00D0);
    wreg(a, R_DMACON, 0x8000 | DMA_EN | DMA_COP | DMA_BPL);
    amiga_run_frame(a);
    amiga_run_frame(a);

    #define PIX(line, lores_x) fb[((line) - DISPLAY_Y0) * DISPLAY_W + ((lores_x) - DISPLAY_X0) * 2]
    CHECK(PIX(50, 0x60) == 0xFF0000);          /* border above the split  */
    CHECK(PIX(150, 0x60) == 0x00FF00);         /* after WAIT line 100     */
    CHECK(PIX(270, 0x60) == 0x0000FF);         /* after the line-255 trick */
    CHECK(PIX(50, 0x81) == 0xFFFFFF);          /* first 4 pixels: colour 1 */
    CHECK(PIX(50, 0x84) == 0xFFFFFF);
    CHECK(PIX(50, 0x85) == 0xFF0000);          /* then colour 0            */
    CHECK(PIX(43, 0x81) == 0xFF0000);          /* above the display window */
    CHECK(a->custom.bplpt[0] == 0x6000 + 256 * 40);   /* 20 words x 256 lines */
    #undef PIX
    a->framebuffer = NULL;
}

/* Sprites: DMA with a two-line sprite, playfield priority, manual
 * (register) mode with an attached pair; then the mouse and buttons. */
static void test_sprites(amiga_t *a)
{
    static uint32_t fb[DISPLAY_W * DISPLAY_H];
    memset(chip, 0, sizeof chip);
    amiga_init(a, chip, rom, sizeof rom);
    a->framebuffer = fb;
    #define PIX(line, lores_x) fb[((line) - DISPLAY_Y0) * DISPLAY_W + ((lores_x) - DISPLAY_X0) * 2]

    wreg(a, 0x180, 0x0000);                    /* COLOR00 black            */
    wreg(a, 0x182, 0x0FFF);                    /* COLOR01 white            */
    wreg(a, 0x1A2, 0x0F00);                    /* COLOR17 red              */
    wreg(a, 0x1A4, 0x00F0);                    /* COLOR18 green            */
    wreg(a, 0x1A6, 0x000F);                    /* COLOR19 blue             */
    wreg(a, R_BPLCON0, 0x1200);
    wptr(a, R_BPL1PTH, 0x6000);
    wreg(a, R_DIWSTRT, 0x2C81); wreg(a, R_DIWSTOP, 0x2CC1);
    wreg(a, R_DDFSTRT, 0x0038); wreg(a, R_DDFSTOP, 0x00D0);
    /* Playfield colour 1 at lores $99-$A0 on line 65 (plane row 21). */
    put16(0x6000 + 21 * 40 + 2, 0x00FF);

    /* Sprite 0 at line 64, lores $90, two lines tall; the rest are empty. */
    put16(0x7000, 0x4048); put16(0x7002, 0x4200);      /* POS, CTL          */
    put16(0x7004, 0xA000); put16(0x7006, 0x6000);      /* colours 17,18,19  */
    put16(0x7008, 0xFFFF); put16(0x700A, 0x0000);      /* 16 x colour 17    */
    for (int i = 0; i < 8; i++) wptr(a, R_SPR0PTH + (uint32_t)i * 4, i ? 0x7100 : 0x7000);
    wreg(a, R_BPLCON2, 0x0000);                /* playfield in front of all */
    wreg(a, R_DMACON, 0x8000 | DMA_EN | DMA_BPL | DMA_SPR);
    /* The copper isn't running, so reload the pointers for the 2nd frame. */
    amiga_run_frame(a);
    for (int i = 0; i < 8; i++) wptr(a, R_SPR0PTH + (uint32_t)i * 4, i ? 0x7100 : 0x7000);
    wptr(a, R_BPL1PTH, 0x6000);
    amiga_run_frame(a);

    CHECK(PIX(64, 0x90) == 0xFF0000);          /* colour 17               */
    CHECK(PIX(64, 0x91) == 0x00FF00);          /* colour 18               */
    CHECK(PIX(64, 0x92) == 0x0000FF);          /* colour 19               */
    CHECK(PIX(64, 0x93) == 0x000000);          /* transparent             */
    CHECK(PIX(63, 0x90) == 0x000000);          /* above VSTART            */
    CHECK(PIX(65, 0x90) == 0xFF0000 && PIX(65, 0x98) == 0xFF0000);
    CHECK(PIX(65, 0x9A) == 0xFFFFFF);          /* BPLCON2=0: playfield wins */
    CHECK(PIX(65, 0xA0) == 0xFFFFFF);
    CHECK(PIX(66, 0x90) == 0x000000);          /* VSTOP                   */
    CHECK(a->custom.spr[0].pt == 0x700C + 4);  /* fetched the end words    */

    wreg(a, R_BPLCON2, 0x0024);                /* sprites in front        */
    for (int i = 0; i < 8; i++) wptr(a, R_SPR0PTH + (uint32_t)i * 4, i ? 0x7100 : 0x7000);
    wptr(a, R_BPL1PTH, 0x6000);
    amiga_run_frame(a);
    CHECK(PIX(65, 0x9A) == 0xFF0000);
    CHECK(PIX(65, 0xA0) == 0xFFFFFF);          /* past the sprite         */

    /* Manual mode: DMA off, the CPU writes the registers. Sprite 3 attached
     * to sprite 2 gives a 4-bit colour: odd bits 2-3, even bits 0-1. */
    wreg(a, R_DMACON, DMA_SPR);
    amiga_run_frame(a);
    wreg(a, 0x1B2, 0x0FF0);                    /* COLOR25 yellow          */
    wreg(a, 0x1AA, 0x0F0F);                    /* COLOR21 magenta         */
    wreg(a, R_SPR0POS + 16, 0x5050); wreg(a, R_SPR0POS + 18, 0x0000);
    wreg(a, R_SPR0POS + 22, 0x0000); wreg(a, R_SPR0POS + 20, 0x8000);
    wreg(a, R_SPR0POS + 24, 0x5050); wreg(a, R_SPR0POS + 26, 0x0080);   /* ATT */
    wreg(a, R_SPR0POS + 30, 0x8000); wreg(a, R_SPR0POS + 28, 0x0000);
    wptr(a, R_BPL1PTH, 0x6000);
    amiga_run_frame(a);
    CHECK(PIX(100, 0xA0) == 0xFFFF00);         /* (2 << 2 | 1) + 16 = 25  */
    CHECK(PIX(100, 0xA1) == 0x000000);
    wreg(a, R_SPR0POS + 26, 0x0000);           /* not attached: disarms   */
    wptr(a, R_BPL1PTH, 0x6000);
    amiga_run_frame(a);
    CHECK(PIX(100, 0xA0) == 0xFF00FF);         /* sprite 2 alone: colour 21 */
    wreg(a, R_SPR0POS + 18, 0x0000);           /* CTL disarms sprite 2 too */
    wptr(a, R_BPL1PTH, 0x6000);
    amiga_run_frame(a);
    CHECK(PIX(100, 0xA0) == 0x000000);
    #undef PIX
    a->framebuffer = NULL;

    /* Mouse counters wrap at 8 bits; JOYTEST sets bits 7-2. */
    amiga_mouse_move(a, 5, -3);
    CHECK(bus_read16(a, 0xDFF00A) == 0xFD05);
    amiga_mouse_move(a, 300, 0);
    CHECK((bus_read16(a, 0xDFF00A) & 0xFF) == (uint8_t)(5 + 300));
    wreg(a, R_JOYTEST, 0x0000);
    CHECK(bus_read16(a, 0xDFF00A) == 0x0101);
    /* Buttons: left = CIA-A PA6 low, right = POTGOR bit 10 low. */
    CHECK(bus_read8(a, 0xBFE001) & 0x40);
    a->buttons = AMIGA_BTN_LMB | AMIGA_BTN_RMB;
    CHECK(!(bus_read8(a, 0xBFE001) & 0x40));
    CHECK(!(bus_read16(a, 0xDFF016) & 0x0400));
    a->buttons = AMIGA_BTN_FIRE2;
    CHECK(!(bus_read8(a, 0xBFE001) & 0x80) && (bus_read16(a, 0xDFF016) & 0x0400));
    a->buttons = 0;
}

/* Paula audio: pitch, volume, stereo placement, block interrupts,
 * manual mode and the LED filter, measured in the 48 kHz output. */
static int16_t snd[AUDIO_BUF_FRAMES * 2 * 60];
static uint32_t record(amiga_t *a, int frames, int *irqs, int channel)
{
    uint32_t n = 0;
    *irqs = 0;
    for (int f = 0; f < frames; f++) {
        for (uint32_t l = 0; l < PAL_LINES_PER_FRAME; l++) {
            amiga_run_line(a);
            if (a->custom.intreq & (INT_AUD0 << channel)) {
                (*irqs)++;
                a->custom.intreq &= (uint16_t)~(INT_AUD0 << channel);
            }
        }
        n += audio_take(a, snd + n * 2, AUDIO_BUF_FRAMES);
    }
    return n;
}
static int rising(const int16_t *s, uint32_t n, int side)
{
    int c = 0;
    for (uint32_t i = 1; i < n; i++) c += s[(i - 1) * 2 + side] < 0 && s[i * 2 + side] >= 0;
    return c;
}
static int peak(const int16_t *s, uint32_t n, int side, uint32_t from)
{
    int p = 0;
    for (uint32_t i = from; i < n; i++) {
        int v = s[i * 2 + side] < 0 ? -s[i * 2 + side] : s[i * 2 + side];
        if (v > p) p = v;
    }
    return p;
}

static void test_audio(amiga_t *a)
{
    memset(chip, 0, sizeof chip);
    amiga_init(a, chip, rom, sizeof rom);
    a->cpu_enabled = false;
    int irqs;

    /* A 4-sample square wave at period 443: 3546895 / (4 x 443) = 2001.6 Hz.
     * 50 PAL frames are 50 x 313 x 227 colour clocks = 1.0016 s, so expect
     * 48077 output samples, 2004.8 cycles and 2004.8 two-word blocks. */
    put16(0x8000, 0x7F7F); put16(0x8002, 0x8080);
    wptr(a, 0x0A0, 0x8000); wreg(a, 0x0A4, 2); wreg(a, 0x0A6, 443); wreg(a, 0x0A8, 64);
    wreg(a, R_DMACON, 0x8000 | DMA_EN | 0x0001);
    uint32_t n = record(a, 50, &irqs, 0);
    printf("  audio: %u samples, %d cycles, %d interrupts in 50 frames\n", n, rising(snd, n, 0), irqs);
    CHECK(n >= 48075 && n <= 48078);                     /* 48 kHz             */
    int hz = rising(snd, n, 0);
    CHECK(hz >= 2004 && hz <= 2006);
    CHECK(peak(snd, n, 0, 0) >= 16000 && peak(snd, n, 0, 0) <= 16384);  /* full volume */
    CHECK(peak(snd, n, 1, 0) == 0);                       /* channel 0 is left  */
    CHECK(irqs >= 2004 && irqs <= 2006);                  /* one per 2-word block */

    wreg(a, 0x0A8, 16);                                   /* volume 16 of 64    */
    n = record(a, 5, &irqs, 0);
    CHECK(peak(snd, n, 0, 100) >= 3900 && peak(snd, n, 0, 100) <= 4100);

    /* The LED filter (CIA-A PA1 low) cuts an 8.9 kHz square to a fraction. */
    wreg(a, 0x0A6, 100); wreg(a, 0x0A8, 64);
    n = record(a, 5, &irqs, 0);
    int open = peak(snd, n, 0, 100);
    bus_write8(a, 0xBFE201, 0x03); bus_write8(a, 0xBFE001, 0x01);   /* PA1 low */
    n = record(a, 5, &irqs, 0);
    CHECK(open > 15000 && peak(snd, n, 0, 100) < open / 4);
    bus_write8(a, 0xBFE001, 0x03);

    /* DMA off: silence. */
    wreg(a, R_DMACON, 0x0001);
    n = record(a, 2, &irqs, 0);
    CHECK(peak(snd, n, 0, 100) == 0);

    /* Manual mode on channel 1 (right): an interrupt as the word starts,
     * then it holds the last sample until another word is written. */
    a->custom.intreq = 0;
    wreg(a, 0x0B6, 200); wreg(a, 0x0B8, 64);
    wreg(a, 0x0BA, 0x7F81);
    CHECK(a->custom.intreq & (INT_AUD0 << 1));
    a->custom.intreq = 0;
    n = record(a, 1, &irqs, 1);
    CHECK(irqs == 0 && peak(snd, n, 1, 0) >= 16000);
    CHECK(snd[(n - 1) * 2 + 1] == -127 * 64 * 2);          /* held low byte      */
    CHECK(peak(snd, n, 0, 0) == 0);
    a->cpu_enabled = true;
}

/* Keyboard: codes arrive in CIA-A's SDR rotated and inverted, one at a
 * time, each released by the computer's handshake on CRA bit 6. */
static uint8_t wire(uint8_t code) { return (uint8_t)~(code << 1 | code >> 7); }
static void lines(amiga_t *a, unsigned n) { while (n--) amiga_run_line(a); }
static void handshake(amiga_t *a)
{
    bus_write8(a, 0xBFEE01, 0x40);             /* SPMODE output: KDAT low */
    lines(a, 2);
    bus_write8(a, 0xBFEE01, 0x00);             /* released                */
}
/* Read ICR (clears it); true if the serial port interrupt was pending. */
static bool sp_pending(amiga_t *a) { return bus_read8(a, 0xBFED01) & CIA_ICR_SP; }

static void test_keyboard(amiga_t *a)
{
    memset(chip, 0, sizeof chip);
    amiga_init(a, chip, rom, sizeof rom);
    a->cpu_enabled = false;

    /* Power-up: $FD, and nothing more until the handshake. */
    lines(a, 4);
    CHECK(sp_pending(a) && bus_read8(a, 0xBFEC01) == wire(KBD_POWERUP_START));
    lines(a, 100);
    CHECK(!sp_pending(a));
    handshake(a);
    lines(a, 4);
    CHECK(sp_pending(a) && bus_read8(a, 0xBFEC01) == wire(KBD_POWERUP_END));
    handshake(a);
    lines(a, 10);
    CHECK(!sp_pending(a));

    /* A key press and release: 'a' is $20. */
    keyboard_key(a, 0x20, true);
    keyboard_key(a, 0x20, false);
    lines(a, 4);
    CHECK(sp_pending(a) && bus_read8(a, 0xBFEC01) == 0xBF);
    handshake(a); lines(a, 4);
    CHECK(sp_pending(a) && bus_read8(a, 0xBFEC01) == wire(0xA0));
    CHECK(wire(0xA0) == 0xBE);

    /* No handshake for 143 ms: $F9 (lost sync), then the code again. */
    keyboard_key(a, 0x21, true);
    handshake(a); lines(a, 4);
    CHECK(sp_pending(a) && bus_read8(a, 0xBFEC01) == wire(0x21));
    lines(a, 2240);
    CHECK(sp_pending(a) && bus_read8(a, 0xBFEC01) == wire(KBD_LOST_SYNC));
    handshake(a); lines(a, 4);
    CHECK(sp_pending(a) && bus_read8(a, 0xBFEC01) == wire(0x21));
    handshake(a); lines(a, 4);

    /* Nothing is sent while the computer holds KDAT low. */
    keyboard_key(a, 0x21, false);
    bus_write8(a, 0xBFEE01, 0x40);
    lines(a, 20);
    CHECK(!sp_pending(a));
    bus_write8(a, 0xBFEE01, 0x00);
    lines(a, 4);
    CHECK(sp_pending(a) && bus_read8(a, 0xBFEC01) == wire(0xA1));
    handshake(a); lines(a, 4);

    /* Caps Lock: "down" when it latches, "up" on the next press. */
    keyboard_key(a, KEY_CAPS, true);  keyboard_key(a, KEY_CAPS, false);
    lines(a, 4);
    CHECK(sp_pending(a) && bus_read8(a, 0xBFEC01) == wire(KEY_CAPS));
    handshake(a); lines(a, 10);
    CHECK(!sp_pending(a));                     /* the release isn't sent */
    keyboard_key(a, KEY_CAPS, true);
    lines(a, 4);
    CHECK(sp_pending(a) && bus_read8(a, 0xBFEC01) == wire(KEY_CAPS | KEY_RELEASE));
    handshake(a); lines(a, 4);

    /* Ctrl-Amiga-Amiga resets the machine; the keyboard starts over. */
    bus_write8(a, 0xBFE201, 0x03); bus_write8(a, 0xBFE001, 0x00);   /* overlay off */
    keyboard_key(a, KEY_CTRL, true);
    keyboard_key(a, KEY_LAMIGA, true);
    keyboard_key(a, KEY_RAMIGA, true);
    lines(a, 1);
    CHECK(bus_read8(a, 0xBFE201) == 0x00);     /* CIAs reset: DDRA back to input */
    CHECK(a->kbd.count == 2 && a->kbd.queue[a->kbd.head] == KBD_POWERUP_START);

    /* USB HID usages. */
    CHECK(keyboard_from_hid(0x04) == 0x20);    /* a           */
    CHECK(keyboard_from_hid(0x1D) == 0x31);    /* z           */
    CHECK(keyboard_from_hid(0x27) == 0x0A);    /* 0           */
    CHECK(keyboard_from_hid(0x35) == 0x00);    /* `           */
    CHECK(keyboard_from_hid(0x28) == KEY_RETURN && keyboard_from_hid(0x58) == 0x43);
    CHECK(keyboard_from_hid(0x3A) == KEY_F1 && keyboard_from_hid(0x43) == 0x59);
    CHECK(keyboard_from_hid(0x44) == -1);      /* F11: no Amiga key */
    CHECK(keyboard_from_hid(0xE3) == KEY_LAMIGA && keyboard_from_hid(0xE4) == KEY_CTRL);
    CHECK(keyboard_from_hid(0x64) == 0x30 && keyboard_from_hid(0x32) == 0x2B);
    a->cpu_enabled = true;
}

static uint8_t adf[ADF_SIZE];

static void fill_track_pattern(uint8_t *data, int track, uint8_t salt)
{
    for (int i = 0; i < ADF_TRACK_BYTES; i++) data[i] = (uint8_t)(i * 7 + track * 13 + salt + (i >> 9));
}

static void test_mfm(void)
{
    static uint16_t mfm[MFM_TRACK_WORDS];
    static uint8_t in[ADF_TRACK_BYTES], out[ADF_TRACK_BYTES];
    fill_track_pattern(in, 37, 1);
    mfm_encode_track(mfm, in, 37);
    CHECK(mfm[2] == MFM_SYNC && mfm[3] == MFM_SYNC);
    /* MFM never has two adjacent 1 bits, nor more than three 0 bits in a row. */
    int legal = 1;
    for (int i = 4; i < ADF_SECTORS * MFM_SECTOR_WORDS; i++) {
        uint32_t two = (uint32_t)mfm[i - 1] << 16 | mfm[i];
        if (two & (two << 1)) legal = 0;
        if (mfm[i] != MFM_SYNC && mfm[i - 1] != MFM_SYNC)
            for (int b = 0; b < 13; b++) if (!((two >> b) & 0xF)) legal = 0;
    }
    CHECK(legal);
    memset(out, 0, sizeof out);
    CHECK(mfm_decode_track(mfm, MFM_TRACK_WORDS, out, 37) == 0x7FF);
    CHECK(memcmp(in, out, sizeof in) == 0);
    CHECK(mfm_decode_track(mfm, MFM_TRACK_WORDS, out, 36) == 0);      /* wrong track */
    mfm[100] ^= 0x0100;                                                /* a data bit in sector 0 */
    CHECK(mfm_decode_track(mfm, MFM_TRACK_WORDS, out, 37) == 0x7FE);   /* checksum catches it */
}

static int run_until_intreq(amiga_t *a, uint16_t bit, int max_lines)
{
    for (int i = 0; i < max_lines; i++) {
        amiga_run_line(a);
        if (a->custom.intreq & bit) return i + 1;
    }
    return -1;
}

static void test_disk_dma(amiga_t *a)
{
    for (int t = 0; t < ADF_TRACKS; t++) fill_track_pattern(adf + t * ADF_TRACK_BYTES, t, 0);
    memset(chip, 0, sizeof chip);
    amiga_init(a, chip, rom, sizeof rom);
    amiga_insert_disk(a, adf, false);

    /* Power-on: /CHNG low until the head is stepped with a disk in. */
    bus_write8(a, 0xBFD100, 0x77);                 /* select DF0, motor on */
    bus_write8(a, 0xBFD300, 0xFF);                 /* CIA-B DDRB: outputs  */
    CHECK(!(bus_read8(a, 0xBFE001) & 0x04));
    bus_write8(a, 0xBFD100, 0x74); bus_write8(a, 0xBFD100, 0x75);   /* step in  */
    bus_write8(a, 0xBFD100, 0x76); bus_write8(a, 0xBFD100, 0x77);   /* step out */
    CHECK(bus_read8(a, 0xBFE001) & 0x04);          /* disk present          */
    CHECK(bus_read8(a, 0xBFE001) & 0x08);          /* not write-protected   */

    /* Index pulses reach CIA-B FLAG: 5 turns a second. */
    a->cia_b.icr_data = 0;
    run_until_intreq(a, 0, PAL_LINES_PER_FRAME * 11);   /* just runs ~220 ms */
    CHECK(a->cia_b.icr_data & CIA_ICR_FLG);

    /* Read track 0 (cylinder 0, upper side 1 when /SIDE is low = track 1). */
    wreg(a, 0x09E, 0x8000 | 0x0400);               /* ADKCON: WORDSYNC     */
    wreg(a, 0x07E, MFM_SYNC);
    wptr(a, 0x020, 0x10000);
    wreg(a, R_DMACON, 0x8000 | DMA_EN | 0x0010);   /* disk DMA on          */
    wreg(a, R_INTREQ, 0x7FFF);
    wreg(a, 0x024, 0x8000 | 6400);
    wreg(a, 0x024, 0x8000 | 6400);                 /* second write starts it */
    int lines = run_until_intreq(a, INT_DSKBLK, 20000);
    printf("  disk: track read in %d lines (%d ms)\n", lines, lines * 64 / 1000);
    CHECK(lines > 3000 && lines < 7000);           /* ~200-400 ms at real speed */
    CHECK(a->custom.intreq & INT_DSKSYN);
    static uint16_t buf[6400];
    for (int i = 0; i < 6400; i++) buf[i] = chip16(0x10000 + (uint32_t)i * 2);
    static uint8_t got[ADF_TRACK_BYTES];
    CHECK(mfm_decode_track(buf, 6400, got, 0) == 0x7FF);
    CHECK(memcmp(got, adf, ADF_TRACK_BYTES) == 0);

    /* Write cylinder 1, upper side (track 3) and check the ADF changed. */
    bus_write8(a, 0xBFD100, 0x74); bus_write8(a, 0xBFD100, 0x75);   /* to cylinder 1 */
    bus_write8(a, 0xBFD100, 0x71);                 /* /SIDE low: upper head  */
    static uint8_t fresh[ADF_TRACK_BYTES];
    static uint16_t mfm[MFM_TRACK_WORDS];
    fill_track_pattern(fresh, 3, 99);
    mfm_encode_track(mfm, fresh, 3);
    for (int i = 0; i < MFM_TRACK_WORDS; i++) put16(0x20000 + (uint32_t)i * 2, mfm[i]);
    wptr(a, 0x020, 0x20000);
    wreg(a, R_INTREQ, 0x7FFF);
    wreg(a, 0x024, 0xC000 | MFM_TRACK_WORDS);
    wreg(a, 0x024, 0xC000 | MFM_TRACK_WORDS);
    CHECK(run_until_intreq(a, INT_DSKBLK, 20000) > 0);
    CHECK(memcmp(adf + 3 * ADF_TRACK_BYTES, fresh, ADF_TRACK_BYTES) == 0);
    CHECK(a->df0.dirty);
    CHECK(adf[2 * ADF_TRACK_BYTES] == (uint8_t)(2 * 13));   /* neighbour untouched */

    /* Ejecting pulls /CHNG low again. */
    amiga_insert_disk(a, NULL, false);
    CHECK(!(bus_read8(a, 0xBFE001) & 0x04));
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
    test_floppy(&a);
    test_mfm();
    test_disk_dma(&a);
    test_blitter(&a);
    test_display(&a);
    test_sprites(&a);
    test_audio(&a);
    test_keyboard(&a);
    test_cpu(&a);
    printf("%d/%d checks passed\n", total - failures, total);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
