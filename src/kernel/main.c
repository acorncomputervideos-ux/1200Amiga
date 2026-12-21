/*
 * main.c - boot sequence, shared by every platform.
 *
 * Brings up the console, finds and checks the Kickstart, builds the A1200,
 * runs the chipset self-test, then starts the 68EC020.
 *
 *  - With a Kickstart: runs it and reports how far it got.
 *  - Without one: runs the built-in test program (tests/rom/testrom.s),
 *    checks its results, and reports emulation speed.
 */
#include <string.h>

#include "../core/amiga.h"
#include "../core/cpu.h"
#include "../core/memory.h"
#include "../core/rom.h"
#include "../lib/kprintf.h"
#include "../platform/platform.h"

#define VERSION "0.3.0"

#include "../../tests/rom/testrom.inc"

static uint8_t chip_ram[CHIP_RAM_SIZE] __attribute__((aligned(16)));
static uint8_t builtin_rom[ROM_SIZE_MAX] __attribute__((aligned(16)));
static uint32_t framebuffer[DISPLAY_W * DISPLAY_H] __attribute__((aligned(64)));
static amiga_t machine;

int mmu_enabled(void) __attribute__((weak));

static int check(const char *what, int ok)
{
    kprintf("  [%s] %s\n", ok ? " ok " : "FAIL", what);
    return ok;
}

static int chipset_selftest(amiga_t *a, const rom_info_t *rom)
{
    int ok = 1;
    kputs("Chipset self-test:\n");
    ok &= check("reset SSP read through ROM overlay", bus_read32(a, 0) == rom->initial_ssp);
    ok &= check("reset PC read through ROM overlay",  bus_read32(a, 4) == rom->initial_pc);
    ok &= check("Alice reports AGA PAL", ((bus_read16(a, 0xDFF004) >> 8) & 0x7F) == ALICE_ID_PAL);
    ok &= check("Lisa reports AGA", (bus_read16(a, 0xDFF07C) & 0xFF) == LISA_ID);

    /* What Kickstart does first: drive CIA-A PA0 low to drop the overlay. */
    bus_write8(a, 0xBFE201, 0x03);
    bus_write8(a, 0xBFE001, 0x00);
    bus_write32(a, 0, 0x12345678);
    ok &= check("overlay off: chip RAM visible at $0", bus_read32(a, 0) == 0x12345678);
    bus_write32(a, 0, 0);
    return ok;
}

/* Run n frames; returns elapsed host microseconds. With present set, the
 * platform sees every frame and supplies the buttons. */
static uint32_t frame_no;
static uint64_t run_frames(amiga_t *a, int n, bool present)
{
    uint64_t t0 = plat_ticks();
    for (int i = 0; i < n; i++) {
        if (present) {
            plat_input_t in;
            plat_poll_input(frame_no + 1, &in);
            a->buttons = (uint8_t)in.buttons;
            amiga_mouse_move(a, in.mouse_dx, in.mouse_dy);
            for (unsigned k = 0; k < in.nkeys && k < PLAT_MAX_KEYS; k++)
                keyboard_key(a, in.keys[k] & 0x7F, !(in.keys[k] & KEY_RELEASE));
        }
        amiga_run_frame(a);
        static int16_t sound[AUDIO_BUF_FRAMES * 2];
        uint32_t got = audio_take(a, sound, AUDIO_BUF_FRAMES);
        if (present) {
            plat_audio(sound, got);
            plat_present(a->framebuffer, DISPLAY_W, DISPLAY_H, ++frame_no);
        }
    }
    return (plat_ticks() - t0) * 1000000u / plat_tick_hz();
}

static void report_speed(int frames, uint64_t us)
{
    uint64_t emulated_us = (uint64_t)frames * 20000u;   /* PAL: 20 ms a frame */
    uint64_t pct = us ? emulated_us * 100u / us : 0;
    kprintf("  %d frames (%lu ms of A1200 time) took %lu ms: %lu%% of real speed\n",
            frames, (unsigned long)(emulated_us / 1000), (unsigned long)(us / 1000),
            (unsigned long)pct);
}

static void dump_cpu(void)
{
    kprintf("  PC=$%06x SR=$%04x", cpu_pc(), cpu_sr());
    for (int i = 0; i < 8; i++) kprintf("%sD%d=$%08x", i % 4 ? " " : "\n  ", i, cpu_reg(i));
    for (int i = 0; i < 8; i++) kprintf("%sA%d=$%08x", i % 4 ? " " : "\n  ", i, cpu_reg(8 + i));
    kputs("\n");
}

static uint32_t chip32(uint32_t addr)
{
    return (uint32_t)chip_ram[addr] << 24 | chip_ram[addr + 1] << 16 |
           chip_ram[addr + 2] << 8 | chip_ram[addr + 3];
}

static int run_builtin_test(amiga_t *a)
{
    kputs("\nRunning the built-in 68k test program for 1 s of A1200 time...\n");
    uint64_t us = run_frames(a, 50, false);
    int ok = 1;
    uint32_t vbl = chip32(0x1000), cia = chip32(0x1004), loops = chip32(0x1008);
    ok &= check("overlay dropped, RESET instruction restored it", chip32(0x1010) == 0xC0DE);
    ok &= check("FPU instruction trapped (68EC020 has no FPU)", chip32(0x100C) == 1);
    ok &= check("50 Hz vertical blank interrupts (level 3)", vbl >= 49 && vbl <= 50);
    ok &= check("100 Hz CIA-A timer interrupts (level 2)", cia >= 98 && cia <= 101);
    kprintf("  VERTB=%u CIA-A=%u main loop=%u\n", vbl, cia, loops);
    report_speed(50, us);
    return ok;
}

static void run_kickstart(amiga_t *a, int seconds)
{
    kprintf("\nRunning the ROM for %d s of A1200 time...\n", seconds);
    for (int t = 0; t < seconds; ) {
        int step = seconds - t < 4 ? seconds - t : 4;
        uint64_t us = run_frames(a, step * 50, true);
        t += step;
        kprintf("  t=%2ds", t);
        report_speed(step * 50, us);
    }
    const custom_t *c = &a->custom;
    kprintf("  DMACON=$%04x INTENA=$%04x BPLCON0=$%04x blits=%u unmapped reads=%u writes=%u\n",
            c->dmacon, c->intena, c->regs[R_BPLCON0 >> 1], c->blits,
            a->unmapped_reads, a->unmapped_writes);
    dump_cpu();
    if (a->df0.image) {
        kprintf("  DF0: cylinder %u, %s\n", a->df0.cylinder,
                a->df0.dirty || a->df0.track_written ? "written to" : "not written to");
        floppy_flush(&a->df0);
        if (a->df0.dirty) plat_adf_changed(a->df0.image);
    }
    plat_present(a->framebuffer, DISPLAY_W, DISPLAY_H, PLAT_LAST_FRAME);
}

static void describe_disk(const uint8_t *adf)
{
    static const char *const fs[] = { "OFS", "FFS", "OFS-INTL", "FFS-INTL",
                                      "OFS-DC", "FFS-DC", "OFS-LNFS", "FFS-LNFS" };
    if (adf[0] == 'D' && adf[1] == 'O' && adf[2] == 'S' && adf[3] < 8)
        kprintf("DF0: AmigaDOS disk (%s)\n", fs[adf[3]]);
    else
        kprintf("DF0: non-DOS disk (custom boot block)\n");
}

/* Copy the test program into a 512 KB ROM with a valid checksum. */
static const uint8_t *make_builtin_rom(size_t *size)
{
    memcpy(builtin_rom, testrom, sizeof testrom);
    uint32_t fix = ~rom_checksum(builtin_rom, sizeof builtin_rom);
    uint8_t *p = builtin_rom + sizeof builtin_rom - 24;
    p[0] = (uint8_t)(fix >> 24); p[1] = (uint8_t)(fix >> 16);
    p[2] = (uint8_t)(fix >> 8);  p[3] = (uint8_t)fix;
    *size = sizeof builtin_rom;
    return builtin_rom;
}

void kernel_main(void)
{
    plat_init();
    kprintf("\n1200Amiga " VERSION " - bare-metal A1200 emulator\n");
    kprintf("Platform: %s, timer %lu Hz", plat_name(), (unsigned long)plat_tick_hz());
    if (mmu_enabled) kprintf(", MMU+caches %s", mmu_enabled() ? "on" : "OFF");
    kputs("\n\n");

    size_t rom_size = 0;
    const uint8_t *rom = plat_rom(&rom_size);
    rom_info_t info;
    int builtin = 0;
    if (rom) {
        rom_status_t st = rom_check(rom, rom_size, &info);
        if (st != ROM_OK) {
            kprintf("Kickstart rejected: %s\n", rom_status_str(st));
            rom = 0;
        }
    } else {
        kputs("No Kickstart at the load address (see docs/BOOTING.md).\n");
    }
    if (!rom) {
        kputs("Using the built-in test program instead.\n");
        rom = make_builtin_rom(&rom_size);
        rom_check(rom, rom_size, &info);
        builtin = 1;
    } else {
        kprintf("Kickstart: %s, exec %u.%u, %u KB\n", info.name, info.version,
                info.revision, info.size / 1024);
    }
    size_t ext_size = 0;
    const uint8_t *ext = builtin ? 0 : plat_ext_rom(&ext_size);
    rom_info_t ext_info;
    if (ext && rom_check(ext, ext_size, &ext_info) != ROM_OK) ext = 0;
    if (ext) kprintf("Extended ROM at $E00000: %s\n", ext_info.name);

    int adf_wp = 0;
    uint8_t *adf = builtin ? 0 : plat_adf(&adf_wp);
    if (adf) describe_disk(adf);
    kputs("\n");

    amiga_init(&machine, chip_ram, rom, (uint32_t)rom_size);
    if (ext) amiga_set_ext_rom(&machine, ext, (uint32_t)ext_size);
    if (adf) amiga_insert_disk(&machine, adf, adf_wp != 0);
    machine.disk.speed = (uint32_t)plat_disk_speed();
    machine.framebuffer = framebuffer;
    int ok = chipset_selftest(&machine, &info);

    memset(chip_ram, 0, sizeof chip_ram);
    amiga_start_cpu(&machine);           /* resets everything, fetches SSP/PC */
    kprintf("\n68EC020 reset: PC=$%06x\n", cpu_pc());

    if (builtin) {
        ok &= run_builtin_test(&machine);
        kprintf("\n%s. Halting.\n", ok ? "All checks passed" : "SOME CHECKS FAILED");
    } else {
        run_kickstart(&machine, plat_run_seconds(adf ? 90 : 12));
        kprintf("\nChipset self-test %s. Halting.\n", ok ? "passed" : "FAILED");
    }
    plat_halt();
}
