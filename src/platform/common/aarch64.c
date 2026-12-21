/*
 * aarch64.c - code shared by the bare-metal AArch64 platforms:
 * the ARM generic timer and finding the Kickstart image the loader placed
 * at ROM_LOAD_ADDR.
 */
#include "../platform.h"

#include "../../core/rom.h"

#define ROM_LOAD_ADDR     0x48000000UL
#define EXT_ROM_LOAD_ADDR 0x48080000UL

uint64_t plat_ticks(void)
{
    uint64_t v;
    __asm__ volatile("isb; mrs %0, cntpct_el0" : "=r"(v));
    return v;
}

uint64_t plat_tick_hz(void)
{
    uint64_t v;
    __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(v));
    return v;
}

/* There is no filesystem yet, so the loader puts the ROM at a fixed
 * address. We find out its size from which length checksums correctly. */
const uint8_t *plat_rom(size_t *size)
{
    const uint8_t *p = (const uint8_t *)ROM_LOAD_ADDR;
    static const size_t sizes[] = { 512u * 1024u, 256u * 1024u };
    for (unsigned i = 0; i < 2; i++) {
        if (rom_check(p, sizes[i], 0) == ROM_OK) { *size = sizes[i]; return p; }
    }
    if (rom_check(p, 16, 0) == ROM_ENCRYPTED) { *size = 16; return p; }
    *size = 0;
    return 0;
}

const uint8_t *plat_ext_rom(size_t *size)
{
    const uint8_t *p = (const uint8_t *)EXT_ROM_LOAD_ADDR;
    *size = 512u * 1024u;
    return rom_check(p, *size, 0) == ROM_OK ? p : 0;
}

/* No display driver yet: frames stay in memory. */
void plat_present(const uint32_t *fb, int w, int h) { (void)fb; (void)w; (void)h; }
