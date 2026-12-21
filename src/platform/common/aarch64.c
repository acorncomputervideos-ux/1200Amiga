/*
 * aarch64.c - code shared by the bare-metal AArch64 platforms:
 * the ARM generic timer and finding the Kickstart image the loader placed
 * at ROM_LOAD_ADDR.
 */
#include "../platform.h"

#include "../../core/rom.h"

#define ROM_LOAD_ADDR     0x48000000UL
#define EXT_ROM_LOAD_ADDR 0x48080000UL
#define ADF_SIZE_ADDR     0x481FFFF0UL      /* `mw.l 0x481ffff0 ${filesize}` */
#define ADF_LOAD_ADDR     0x48200000UL
#define ADF_BYTES         901120u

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
void plat_present(const uint32_t *fb, int w, int h, uint32_t frame)
{ (void)fb; (void)w; (void)h; (void)frame; }
void plat_audio(const int16_t *samples, uint32_t n) { (void)samples; (void)n; }  /* HDMI audio: milestone 5 */
void plat_poll_input(uint32_t frame, plat_input_t *in)
{ (void)frame; *in = (plat_input_t){0}; }   /* USB input: milestone 4 */

/* The ADF counts as loaded only if U-Boot also stored its size in front of
 * it, so stale memory is never mistaken for a disk. */
uint8_t *plat_adf(int *write_protected)
{
    *write_protected = 0;
    if (*(volatile uint32_t *)ADF_SIZE_ADDR != ADF_BYTES) return 0;
    return (uint8_t *)ADF_LOAD_ADDR;
}

/* Changes stay in RAM until there is a USB storage driver. */
void plat_adf_changed(const uint8_t *adf) { (void)adf; }
int  plat_run_seconds(int suggested) { return suggested; }
int  plat_disk_speed(void) { return 1; }
