/* h6.c - Pi4000 on the THEA1200 (Allwinner H6): memory, addresses, cores,
 * serial port (docs/THEA1200.md). Stands in for pi500.c.
 *
 * SPDX-License-Identifier: MIT
 */
#include <stdint.h>
#include <stddef.h>
#include "support.h"
#include "mmu.h"
#include "tlsf.h"
#include "devicetree.h"
#include "config.h"
#include "A64.h"
#include "pi500.h"

struct pi500_screen pi500_screen;

/* The kernel brings its own device tree: the vendor's describes hundreds of
   devices nobody here asks for, and not the memory layout of h6.h. */
__asm__(
"       .pushsection .rodata.h6_dtb, \"a\" \n"
"       .balign 16                  \n"
"       .globl  h6_dtb              \n"
"h6_dtb:                            \n"
"       .incbin \"" H6_DTB "\"      \n"
"       .balign 16                  \n"
"       .popsection                 \n");
extern const uint8_t h6_dtb[];

/* ---- serial port: UART0, 115200 8N1 as U-Boot left it ------------------- */

static uint64_t ticks(void) { uint64_t t; __asm__ volatile("isb; mrs %0, CNTPCT_EL0" : "=r"(t)); return t; }
static uint64_t hz(void)    { uint64_t f; __asm__ volatile("mrs %0, CNTFRQ_EL0" : "=r"(f)); return f; }

static void uart_byte(uint8_t c)
{
    uint64_t end = ticks() + hz() / 100;            /* never hang on a dead port */
#ifdef H6_QEMU
    while ((h6_rd(H6_UART + 0x18) & 0x20) && ticks() < end) { }
#else
    while (!(h6_rd(H6_UART + 0x14) & 0x20) && ticks() < end) { }
#endif
    h6_wr(H6_UART, c);
}
void pi500_putc(char c)
{
    if (!c) return;
    if (c == '\n') uart_byte('\r');
    uart_byte((uint8_t)c);
}
int h6_getc(void)
{
#ifdef H6_QEMU
    if (h6_rd(H6_UART + 0x18) & 0x10) return -1;
#else
    if (!(h6_rd(H6_UART + 0x14) & 1)) return -1;
#endif
    return (int)(h6_rd(H6_UART) & 0xff);
}

/* What the firmware set up for this core. The shared code reads both the
   physical and the virtual counter, on several cores: "offset" has to be 0. */
void h6_core_report(unsigned core)
{
    uint64_t p, v, el, id;
    int64_t off = INT64_MAX;
    __asm__ volatile("mrs %0, CurrentEL; mrs %1, MIDR_EL1" : "=r"(el), "=r"(id));
    for (int i = 0; i < 16; i++) {                      /* the smallest: something may come between the two */
        __asm__ volatile("isb; mrs %0, CNTPCT_EL0; isb; mrs %1, CNTVCT_EL0" : "=r"(p), "=r"(v));
        int64_t d = (int64_t)(v - p);
        if ((d < 0 ? -d : d) < (off < 0 ? -off : off)) off = d;
    }
    kprintf("[H6] core %d: EL%d, MIDR %08x, timer %d Hz, offset %s\n", core, (int)(el >> 2 & 3), (uint32_t)id, (uint32_t)hz(),
            off > -1000 && off < 1000 ? "0" : "NOT 0 - please report this log");
}

/* ---- device tree --------------------------------------------------------- */

void *pi500_tree_at(void *loader_tree)
{
    kprintf("\n[H6] Pi4000 for THEA1200; loader's x0 is %p\n", loader_tree);
#ifndef H6_QEMU
    /* the watchdogs, in case the loader left one running: "mode", bit 0 */
    h6_wr(H6_WDOG + 0x18, h6_rd(H6_WDOG + 0x18) & ~1u);
    h6_wr(H6_R_WDOG + 0x18, h6_rd(H6_R_WDOG + 0x18) & ~1u);
#endif
    h6_usb_quiet();
    h6_core_report(0);
    return (void *)(uintptr_t)h6_dtb;
}

/* Emu68 offers the Amiga its own drivers for the Pi's SD controllers. The
   nodes exist already when boot() looks: it leaves them alone. */
void pi500_tree(void)
{
    static const char *const name[] = { "brcm-emmc", "brcm-sdhc" };
    static const uint32_t speed = 50, access = 1, verbose = 0;
    for (unsigned i = 0; i < 2; i++) {
        of_node_t *e = dt_make_node(name[i]);
        dt_add_node(dt_find_node("/emu68"), e);
        dt_add_property(e, "status", "disabled", 9);
        dt_add_property(e, "hs-clock-mhz", &speed, 4);
        dt_add_property(e, "whole-drive-access", &access, 4);
        dt_add_property(e, "verbose", &verbose, 4);
    }
}

/* ---- addresses ------------------------------------------------------------ */

#define DEV (MMU_ACCESS | MMU_ALLOW_EL0 | MMU_ATTR_DEVICE)

void pi500_platform_init(void)
{
    /* No Raspberry Pi device exists. Memory that reads as 0 stands for all of
       them, so a leftover access is harmless; the display list gets a piece
       of its own (h6_video.c reads it). */
    arm_flush_cache(H6_PHYS(H6_DUMMY), 0x200000);
    arm_flush_cache(H6_PHYS(H6_HVS), 0x20000);
    for (uintptr_t v = PI500_IO; v < PI500_IO + 0x4000000; v += 0x200000)
        mmu_map(H6_DUMMY, v, 0x200000, DEV, 0);
    mmu_map(H6_HVS, PI500_IO + 0x400000, 0x20000, DEV, 0);
    for (unsigned i = 0; i < 0x200000 / 8; i++) ((volatile uint64_t *)PI500_IO)[i] = 0;
    for (unsigned i = 0; i < 0x20000 / 8; i++) ((volatile uint64_t *)(PI500_IO + 0x400000))[i] = 0;
    h6_video_init();
}

void pi500_screen_map(void)
{
    if (!pi500_screen.base) return;
    mmu_map(pi500_screen.base, pi500_screen.base, (pi500_screen.pitch * pi500_screen.h + 4095) & ~4095ul,
            MMU_ACCESS | MMU_ISHARE | MMU_ALLOW_EL0 | MMU_ATTR_WRITETHROUGH, 0);
}

void pi500_hold(void) { }
void pi500_led(int on) { (void)on; }

/* ---- firmware calls (PSCI) ------------------------------------------------- */

static uint64_t smc(uint64_t f, uint64_t a, uint64_t b, uint64_t c)
{
    register uint64_t x0 __asm__("x0") = f;
    register uint64_t x1 __asm__("x1") = a;
    register uint64_t x2 __asm__("x2") = b;
    register uint64_t x3 __asm__("x3") = c;
    __asm__ volatile(
#ifdef H6_QEMU                                      /* without EL3 QEMU listens to HVC */
        "dsb sy; hvc #0"
#else
        "dsb sy; smc #0"
#endif
        : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3)
        :: "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17", "memory");
    return x0;
}

/* The new core begins with its caches off: all it reads until they are on
   must be in memory. */
void pi500_start_core(unsigned core, uintptr_t entry_phys)
{
    extern void _boot(void);
    arm_flush_cache((uintptr_t)_boot & ~0x1ffffful, KERNEL_SYS_PAGES << 21);
    int64_t rc = (int32_t)smc(0xc4000003u, core, entry_phys, core);
    if (rc) {
        kprintf("[H6] core %d does not start: PSCI %d\n", core, (int)rc);
        for (;;) __asm__ volatile("wfe");
    }
}

void h6_psci(uint32_t function)
{
    smc(function, 0, 0, 0);
    kprintf("[H6] the firmware ignored PSCI %08x - switch off by hand\n", function);
    for (;;) __asm__ volatile("wfi");
}

/* ---- faults before the kernel's own handlers are in place ------------------- */

void __attribute__((used)) h6_exception(uint64_t n, uint64_t esr, uint64_t elr, uint64_t far)
{
    extern volatile unsigned char print_lock;
    static int again;
    print_lock = 0;
    if (!again++) kprintf("\n[H6] EXCEPTION %d: ESR %p ELR %p FAR %p\n", (int)n, esr, elr, far);
    for (;;) __asm__ volatile("wfe");
}
__asm__(
"       .pushsection .text.h6, \"ax\" \n"
"       .balign 2048                \n"
"       .globl  h6_vectors          \n"
"h6_vectors:                        \n"
"       .set    n, 0                \n"
"       .rept   16                  \n"
"       .balign 128                 \n"
"       mov     x0, #n              \n"
"       b       1f                  \n"
"       .set    n, n + 1            \n"
"       .endr                       \n"
"       .balign 128                 \n"
"1:     mrs     x1, ESR_EL1         \n"
"       mrs     x2, ELR_EL1         \n"
"       mrs     x3, FAR_EL1         \n"
"       b       h6_exception        \n"
/* Cores 1 to 3: the one expected fault, taken at EL1 with SP_EL1 or SP_EL0 */
"       .balign 2048                \n"
"       .globl  h6_sec_vectors      \n"
"h6_sec_vectors:                    \n"
"       .rept   16                  \n"
"       .balign 128                 \n"
"       br      x11                 \n"
"       .endr                       \n"
"       .balign 128                 \n"
"       .popsection                 \n");
