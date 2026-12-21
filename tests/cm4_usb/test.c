/* Pi4000: the Compute Module 4's USB (machine/arm/bm_xhci.c, cm4_usb.c,
 * h6_usb.c) alone on QEMU's "virt" board with one xHCI controller. Started by
 * scripts/test-cm4-usb-qemu.sh. No MMU, big endian like the kernel.
 *
 * The device tree here puts the BCM2711's USB controller where QEMU's is, and
 * its PCIe registers into empty memory: no link, as with nothing connected.
 * Not in here: the real controller, its power, and a fast hub (QEMU's is slow).
 *
 * SPDX-License-Identifier: MIT
 */
#include <stdint.h>
#include <stdarg.h>
#include <stddef.h>

__asm__(".section .start, \"ax\"; .globl _start; _start:"
        "movz x0, #0x0800; movk x0, #0x33d0, lsl #16; msr SCTLR_EL1, x0; isb;"     /* big endian */
        "movz x0, #0x4400, lsl #16; mov sp, x0; bl test_main; 1: wfe; b 1b; .previous");

static void out(char c)
{
    while (*(volatile uint32_t *)0x09000018ul & __builtin_bswap32(1u << 5)) ;
    *(volatile uint32_t *)0x09000000ul = __builtin_bswap32((uint8_t)c);
}
void kprintf(const char *f, ...)
{
    va_list a; va_start(a, f);
    for (; *f; f++) {
        if (*f != '%') { out(*f); continue; }
        int w = 0; char pad = ' ';
        if (*++f == '0') pad = '0';
        while (*f >= '0' && *f <= '9') w = w * 10 + *f++ - '0';
        if (*f == 's') { for (const char *s = va_arg(a, const char *); *s; s++) out(*s); continue; }
        uint64_t v = *f == 'p' ? (uint64_t)va_arg(a, void *) : va_arg(a, uint32_t);
        char t[24]; int n = 0, b = *f == 'x' || *f == 'p' ? 16 : 10;
        if (*f == 'd' && (int32_t)v < 0) { out('-'); v = (uint32_t)-(int32_t)v; }
        do t[n++] = "0123456789abcdef"[v % b]; while (v /= b);
        while (w-- > n) out(pad);
        while (n) out(t[--n]);
    }
    va_end(a);
}
void *memset(void *d, int c, size_t n) { uint8_t *p = d; while (n--) *p++ = (uint8_t)c; return d; }
void *memcpy(void *d, const void *s, size_t n) { uint8_t *p = d; const uint8_t *q = s; while (n--) *p++ = *q++; return d; }

/* what the rest of the kernel has */
uintptr_t aga_chip_base = 0x45000000; uint32_t aga_chip_size = 0;
volatile uint64_t bm_m68k_start_tick;
volatile int aga_usb_audio_present;
void aga_usb_audio_run(int on) { (void)on; }
uint32_t aga_usb_audio_rate(void) { return 48000; }
uint32_t aga_usb_audio_fill(void) { return 0; }
uint32_t aga_usb_audio_take(int16_t *d, uint32_t n) { (void)d; (void)n; return 0; }
int bm_osd_audio_usb(void) { return 0; }
int frf_vcia_wheel_pair(uint8_t c) { kprintf("WHEEL %02x\n", c); return 1; }
void frf_vcia_keyboard_raw(uint8_t r) { kprintf("RAW %02x\n", r); }
void aga_virtual_mouse_update(int x, int y, unsigned b) { kprintf("MOUSE %d %d %u\n", x, y, b); }
volatile int bm_kbjoy_layout, bm_rctrl_ramiga;
void frf_vcia_osd_hotkey(void) { kprintf("MENU\n"); }
void bm_pi_reboot(void) { kprintf("REBOOT\n"); for (;;) ; }
void aga_virtual_joy_set(int port, uint16_t j, int f) { kprintf("JOY %d %x %d\n", port, j, f); }
void aga_virtual_pad_auto(int port, int h) { (void)port; (void)h; }
void aga_virtual_pad_buttons(int port, uint32_t b) { (void)port; (void)b; }
uint32_t bm_pad_map(uint32_t raw, int first, int *up, int *autof) { (void)first; (void)up; (void)autof; return raw; }
volatile int bm_pad_port1;
char *strchr(const char *s, int c) { for (; *s; s++) if (*s == c) return (char *)s; return 0; }
int strcmp(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return (uint8_t)*a - (uint8_t)*b; }
int memcmp(const void *a, const void *b, size_t n) { const uint8_t *p = a, *q = b; for (; n--; p++, q++) if (*p != *q) return *p - *q; return 0; }

/* the firmware: only takes USB power */
int aga_mbox_property_slow(uint32_t *b, uint32_t bytes)
{
    kprintf("MAILBOX tag %x, %x %x, %u bytes\n", __builtin_bswap32(b[2]), __builtin_bswap32(b[5]), __builtin_bswap32(b[6]), bytes);
    b[6] = __builtin_bswap32(1); return 0;
}

#include <devicetree.h>
#ifndef STATUS
#define STATUS "okay"
#endif
static uint32_t ranges[] = { 0, 0x7c000000, 0, 0x48000000, 0x02000000,      /* PCIe: zeros in memory */
                             0, 0x7e000000, 0, 0x12000000, 0x01800000,      /* USB: 0x129c0000 */
                             6, 0, 6, 0, 0x40000000 };
static of_property_t p_status = { 0, "status", STATUS, sizeof STATUS }, p_ranges = { 0, "ranges", ranges, sizeof ranges };
static of_property_t p_alias = { 0, "pcie0", "/scb/pcie@7d500000", 19 };
static uint32_t win = 0x13000000;
static of_property_t p_win = { 0, "emu68,pci-mmio-virt", &win, 4 };
static of_node_t root = { 0, 0, "", 0, 0 }, scb, usb = { 0, &scb, "xhci@7e9c0000", 0, &p_status }, pcie = { &usb, &scb, "pcie@7d500000", 0, &p_win },
                 scb = { 0, &root, "scb", &pcie, &p_ranges }, aliases = { 0, &root, "aliases", 0, &p_alias };
of_node_t *dt_find_node(const char *k)
{
    return !strcmp(k, "/scb") ? &scb : !strcmp(k, "/aliases") ? &aliases : !strcmp(k, "/scb/pcie@7d500000") ? &pcie : 0;
}
of_property_t *dt_find_property(void *n, const char *name)
{
    for (of_property_t *p = ((of_node_t *)n)->on_properties; p; p = p->op_next) if (!strcmp(p->op_name, name)) return p;
    return 0;
}
uint32_t dt_get_property_value_u32(void *n, const char *name, uint32_t def, int up)
{
    (void)n; (void)def; (void)up;
    return !strcmp(name, "#address-cells") ? 2 : 1;
}

extern void bm_xhci_main(void);
static uint32_t le(uint32_t v) { return __builtin_bswap32(v); }
void test_main(void)
{
    for (uint32_t d = 0; d < 32; d++) {                              /* what a PC's BIOS does */
        volatile uint32_t *c = (volatile uint32_t *)(0x3f000000ul + (d << 15));
        if (le(c[2]) >> 8 != 0x0c0330u) continue;
        c[4] = le(0x129c0000u); c[5] = 0; c[1] = le(6);
        kprintf("controller placed\n");
    }
    bm_m68k_start_tick = 1;
    bm_xhci_main();
}
