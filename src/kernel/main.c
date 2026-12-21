/*
 * main.c - boot sequence, shared by every platform.
 *
 * Milestone 1: bring up the console, find and check the Kickstart, build
 * the A1200 memory map, confirm the reset vectors come through the ROM
 * overlay, then run the chipset for one emulated second and time it.
 */
#include "../core/amiga.h"
#include "../core/memory.h"
#include "../core/rom.h"
#include "../lib/kprintf.h"
#include "../platform/platform.h"

#define VERSION "0.1.0"

static uint8_t chip_ram[CHIP_RAM_SIZE] __attribute__((aligned(16)));
static amiga_t machine;

static int check(const char *what, int ok)
{
    kprintf("  [%s] %s\n", ok ? " ok " : "FAIL", what);
    return ok;
}

static int selftest(amiga_t *a, const rom_info_t *rom)
{
    int ok = 1;
    kputs("Self-test:\n");
    if (rom) {
        ok &= check("reset SSP read through ROM overlay", bus_read32(a, 0) == rom->initial_ssp);
        ok &= check("reset PC read through ROM overlay",  bus_read32(a, 4) == rom->initial_pc);
    }
    ok &= check("Alice reports AGA PAL", ((bus_read16(a, 0xDFF004) >> 8) & 0x7F) == ALICE_ID_PAL);
    ok &= check("Lisa reports AGA", (bus_read16(a, 0xDFF07C) & 0xFF) == LISA_ID);

    /* What Kickstart does first: drive CIA-A PA0 low to drop the overlay. */
    bus_write8(a, 0xBFE201, 0x03);       /* DDRA: PA0 (OVL), PA1 (LED) out */
    bus_write8(a, 0xBFE001, 0x00);
    bus_write32(a, 0, 0x12345678);
    ok &= check("overlay off: chip RAM visible at $0", bus_read32(a, 0) == 0x12345678);
    bus_write32(a, 0, 0);
    return ok;
}

static void run_one_second(amiga_t *a)
{
    bus_write16(a, 0xDFF09A, 0x8000 | INT_INTEN | INT_VERTB);   /* INTENA */
    uint64_t t0 = plat_ticks();
    for (int i = 0; i < 50; i++) amiga_run_frame(a);
    uint64_t us = (plat_ticks() - t0) * 1000000u / plat_tick_hz();

    kprintf("Ran 50 PAL frames (1 s of Amiga time) in %lu us\n", (unsigned long)us);
    kprintf("  frames=%u  CIA-A TOD=%u  CIA-B TOD=%u  IRQ level=%d  E-clock ticks/s ~%u\n",
            a->custom.frame, a->cia_a.tod, a->cia_b.tod, amiga_irq_level(a),
            (unsigned)(a->cpu_cycles / 20));
}

void kernel_main(void)
{
    plat_init();
    kprintf("\n1200Amiga " VERSION " - bare-metal A1200 emulator\n");
    kprintf("Platform: %s, timer %lu Hz\n\n", plat_name(), (unsigned long)plat_tick_hz());

    size_t rom_size = 0;
    const uint8_t *rom = plat_rom(&rom_size);
    rom_info_t info;
    rom_info_t *have_rom = 0;
    if (!rom) {
        kputs("No Kickstart found at the load address (see docs/BOOTING.md).\n"
              "Continuing with the chipset alone.\n\n");
    } else {
        rom_status_t st = rom_check(rom, rom_size, &info);
        if (st != ROM_OK) {
            kprintf("Kickstart rejected: %s\n\n", rom_status_str(st));
            rom = 0;
        } else {
            have_rom = &info;
            kprintf("Kickstart: %s, exec %u.%u, %u KB, SSP=$%08x PC=$%08x\n\n",
                    info.name, info.version, info.revision, info.size / 1024,
                    info.initial_ssp, info.initial_pc);
        }
    }

    amiga_init(&machine, chip_ram, rom, rom ? (uint32_t)rom_size : 0);
    int ok = selftest(&machine, have_rom);
    kputs("\n68020 core not integrated yet; running the chipset only.\n");
    run_one_second(&machine);
    kprintf("\n%s. Halting.\n", ok ? "All checks passed" : "SOME CHECKS FAILED");
    plat_halt();
}
