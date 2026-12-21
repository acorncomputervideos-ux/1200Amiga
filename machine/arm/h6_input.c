/* h6_input.c - core 1 on the THEA1200: draws the picture (h6_video.c) and turns
 * what is typed on the serial console into Amiga keys (docs/THEA1200.md).
 *
 * Stands in for bm_xhci.c, the Pi 4's USB driver. The THEA1200's own keyboard,
 * mouse and joysticks need the H6's USB controllers: not done yet.
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */
#include <stdint.h>
#include "support.h"
#include "pi500.h"
#include "frf_native_keyboard.h"

/* ---- what bm_xhci.c offers the other files ------------------------------------ */

volatile uint8_t frf_usb_mouse_seen, frf_usb_mouse_buttons, frf_usb_mouse_present, frf_usb_boot_ready;
volatile uint8_t bm_xhci_keyboards, bm_xhci_mice;
static struct frf_native_keyboard keyboard;
extern void frf_vcia_keyboard_raw(uint8_t raw);
static void emit(void *c, uint8_t raw) { (void)c; frf_vcia_keyboard_raw(raw); }
void frf_native_usb_keyboard_boot_report(const uint8_t report[8]) { frf_native_keyboard_report(&keyboard, report, emit, 0); }
int bm_xhci_take_reboot(void) { return frf_native_keyboard_take_reboot(&keyboard); }
int frf_usb_arrow_held(int amiga_code)
{
    uint8_t usage = amiga_code == 0x4C ? 0x52 : amiga_code == 0x4D ? 0x51 :
                    amiga_code == 0x4E ? 0x4F : amiga_code == 0x4F ? 0x50 : 0;
    if (!usage) return 1;
    for (unsigned i = 0; i < 6; i++) if (keyboard.keys[i] == usage) return 1;
    return 0;
}

/* ---- serial console -> USB key codes -------------------------------------------- */

static uint64_t now(void) { uint64_t t; __asm__ volatile("isb; mrs %0, CNTPCT_EL0" : "=r"(t)); return t; }
static uint64_t ms(uint32_t n) { uint64_t f; __asm__ volatile("mrs %0, CNTFRQ_EL0" : "=r"(f)); return f * n / 1000u; }

#include "h6_keymap.h"

void h6_keys(void)
{
    static struct h6_keymap map;
    static uint64_t release, quiet, last;
    uint64_t t = now();
    if (release) {                                      /* a key is down: let go after 40 ms, */
        if (t < release) return;
        static const uint8_t none[8];
        frf_native_usb_keyboard_boot_report(none);
        release = 0; quiet = t + ms(20);
        return;
    }
    if (t < quiet) return;                              /* then 20 ms nothing */
    uint8_t mods, usage;
    int c = h6_getc(), got;
    if (c >= 0) { last = t; got = h6_key(&map, c, &mods, &usage); }
    else got = t > last + ms(50) && h6_key(&map, -1, &mods, &usage);   /* Esc alone */
    if (!got) return;
    uint8_t report[8] = { mods, 0, usage };
    frf_native_usb_keyboard_boot_report(report);
    release = t + ms(40);
}

/* ---- core 1 ------------------------------------------------------------------------ */

void bm_xhci_main(void)
{
    extern volatile uint64_t bm_m68k_start_tick;
    extern void bm_pi_reboot(void);
    uint64_t next = now(), shown = now(), drawn = 0, spent = 0;
    int typing = 0;
    h6_core_report(1);
    for (;;) {
        uint64_t t = now();
        if (t >= next) {
            next += ms(20);
            if (next < t) next = t;                     /* too slow: no catching up */
            if (h6_video_frame()) { drawn++; spent += now() - t; }
        }
        if (!typing && __atomic_load_n(&bm_m68k_start_tick, __ATOMIC_ACQUIRE)) {
            typing = 1;
            kprintf("[H6] the Amiga runs. Keys typed here go to it; F11 settings, F12 floppies\n");
        }
        if (typing) h6_keys();
        if (bm_xhci_take_reboot()) bm_pi_reboot();
        if (t > shown + ms(30000)) {                    /* how much time the picture takes */
            if (drawn) kprintf("[H6] picture: %u in 30 s, %u us each\n", (unsigned)drawn,
                               (unsigned)(spent * 1000u / ms(1) / drawn));
            shown = t; drawn = spent = 0;
        }
        for (uint64_t end = now() + ms(1) / 4; now() < end; ) __asm__ volatile("yield");
    }
}
