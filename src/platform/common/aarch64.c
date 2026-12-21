/*
 * aarch64.c - code shared by the bare-metal AArch64 platforms:
 * the ARM generic timer, and finding the Kickstart / extended ROM / disk.
 *
 * Two delivery methods are supported:
 *
 *  1. U-Boot `go`: the loader places the images at fixed addresses
 *     (ROM_LOAD_ADDR etc.), as docs/BOOTING.md describes.
 *
 *  2. kexec / `booti`: the boot data arrives as an initrd named in the
 *     device tree (/chosen linux,initrd-start/-end). The initrd may be a
 *     raw Kickstart, or a "1200PACK" container holding Kickstart + optional
 *     extended ROM + optional ADF. This is how 1200Amiga is launched from
 *     the stock firmware on THEA1200 (see docs/SOFTMOD.md): the entry stub
 *     saves the DTB pointer into boot_dtb for us.
 */
#include "../platform.h"

#include "../../core/rom.h"

#define ROM_LOAD_ADDR     0x48000000UL
#define EXT_ROM_LOAD_ADDR 0x48080000UL
#define ADF_SIZE_ADDR     0x481FFFF0UL      /* `mw.l 0x481ffff0 ${filesize}` */
#define ADF_LOAD_ADDR     0x48200000UL
#define ADF_BYTES         901120u

/* Set by start.S after the MMU is up: the DTB pointer the loader passed in
 * x0, or 0 when booted with U-Boot `go`. */
volatile unsigned long boot_dtb;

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

/* ---- device tree: find the initrd ---------------------------------------- */

static uint32_t be32(const uint8_t *p)
{ return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

/* Read the initrd range from /chosen. The two properties are unique in a
 * device tree, so we can scan every FDT_PROP without tracking node names.
 * Values may be 4 or 8 bytes, big-endian. Returns the blob and its size, or
 * leaves *size 0. */
static const uint8_t *dtb_initrd(size_t *size)
{
    *size = 0;
    const uint8_t *dtb = (const uint8_t *)boot_dtb;
    if (!dtb || be32(dtb) != 0xd00dfeedu) return 0;

    uint32_t off_struct = be32(dtb + 8), off_strings = be32(dtb + 12);
    uint32_t total = be32(dtb + 4);
    if (off_struct >= total || off_strings >= total) return 0;

    const uint8_t *p = dtb + off_struct, *end = dtb + total;
    uint64_t start = 0, finish = 0;
    int have_start = 0, have_end = 0;

    while (p + 4 <= end) {
        uint32_t tok = be32(p); p += 4;
        if (tok == 0x1u) {                      /* BEGIN_NODE: skip the name */
            while (p < end && *p) p++;
            p = (const uint8_t *)(((uintptr_t)p + 4) & ~(uintptr_t)3);
        } else if (tok == 0x2u || tok == 0x4u) { /* END_NODE / NOP */
            continue;
        } else if (tok == 0x3u) {               /* PROP: len, nameoff, value */
            if (p + 8 > end) break;
            uint32_t len = be32(p), nameoff = be32(p + 4); p += 8;
            const char *name = (const char *)(dtb + off_strings + nameoff);
            const uint8_t *val = p;
            uint64_t v = len == 4 ? be32(val) : len == 8 ? ((uint64_t)be32(val) << 32 | be32(val + 4)) : 0;
            if (len == 4 || len == 8) {
                if (name[0] == 'l' && name[11] == 'd' && name[13] == 's') { start = v; have_start = 1; }   /* linux,initrd-start */
                else if (name[0] == 'l' && name[11] == 'd' && name[13] == 'e') { finish = v; have_end = 1; } /* linux,initrd-end */
            }
            p += (len + 3) & ~3u;
        } else {                                /* END or unknown: stop */
            break;
        }
    }
    if (have_start && have_end && finish > start) {
        *size = (size_t)(finish - start);
        return (const uint8_t *)(uintptr_t)start;   /* DRAM is identity-mapped */
    }
    return 0;
}

/* ---- 1200PACK container --------------------------------------------------- */

static uint32_t le32(const uint8_t *p)
{ return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

/* Resolve kick / ext / adf once, from the initrd if present. A bare initrd
 * is taken as the Kickstart; a "1200PACK" blob carries all three. */
static struct { const uint8_t *p; size_t n; } g_kick, g_ext, g_adf;
static int resolved;

static void resolve(void)
{
    if (resolved) return;
    resolved = 1;
    size_t n;
    const uint8_t *blob = dtb_initrd(&n);
    if (!blob) return;
    if (n >= 8 && blob[0]=='1' && blob[1]=='2' && blob[2]=='0' && blob[3]=='0'
              && blob[4]=='P' && blob[5]=='A' && blob[6]=='C' && blob[7]=='K' && n >= 32) {
        /* magic[8], ver, (off,len) x3, little-endian; offsets within blob. */
        uint32_t ko = le32(blob+12), kl = le32(blob+16);
        uint32_t eo = le32(blob+20), el = le32(blob+24);
        uint32_t ao = le32(blob+28), al = le32(blob+32);
        if (kl && ko + kl <= n) { g_kick.p = blob + ko; g_kick.n = kl; }
        if (el && eo + el <= n) { g_ext.p  = blob + eo; g_ext.n  = el; }
        if (al && ao + al <= n) { g_adf.p  = blob + ao; g_adf.n  = al; }
    } else {
        g_kick.p = blob; g_kick.n = n;          /* bare initrd = Kickstart */
    }
}

/* ---- the platform ROM/disk interface ------------------------------------- */

const uint8_t *plat_rom(size_t *size)
{
    resolve();
    if (g_kick.p) { *size = g_kick.n; return g_kick.p; }

    /* U-Boot `go`: probe the fixed address for a valid size. */
    const uint8_t *p = (const uint8_t *)ROM_LOAD_ADDR;
    static const size_t sizes[] = { 512u * 1024u, 256u * 1024u };
    for (unsigned i = 0; i < 2; i++)
        if (rom_check(p, sizes[i], 0) == ROM_OK) { *size = sizes[i]; return p; }
    if (rom_check(p, 16, 0) == ROM_ENCRYPTED) { *size = 16; return p; }
    *size = 0;
    return 0;
}

const uint8_t *plat_ext_rom(size_t *size)
{
    resolve();
    if (g_ext.p) { *size = g_ext.n; return g_ext.p; }

    const uint8_t *p = (const uint8_t *)EXT_ROM_LOAD_ADDR;
    *size = 512u * 1024u;
    return rom_check(p, *size, 0) == ROM_OK ? p : 0;
}

uint8_t *plat_adf(int *write_protected)
{
    *write_protected = 0;
    resolve();
    if (g_adf.p) return (uint8_t *)(uintptr_t)g_adf.p;

    /* U-Boot `go`: the ADF counts only if its size word was also stored, so
     * stale memory is never mistaken for a disk. */
    if (*(volatile uint32_t *)ADF_SIZE_ADDR != ADF_BYTES) return 0;
    return (uint8_t *)ADF_LOAD_ADDR;
}

/* No display or audio driver yet: frames and samples stay in memory. */
void plat_present(const uint32_t *fb, int w, int h, uint32_t frame)
{ (void)fb; (void)w; (void)h; (void)frame; }
void plat_audio(const int16_t *samples, uint32_t n) { (void)samples; (void)n; }  /* HDMI audio: milestone 5 */
void plat_poll_input(uint32_t frame, plat_input_t *in)
{ (void)frame; *in = (plat_input_t){0}; }   /* USB input: milestone 4 */

/* Changes stay in RAM until there is a USB storage driver. */
void plat_adf_changed(const uint8_t *adf) { (void)adf; }
int  plat_run_seconds(int suggested) { return suggested; }
int  plat_disk_speed(void) { return 1; }
