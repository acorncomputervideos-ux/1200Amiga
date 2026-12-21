/* cm4_usb.c - USB on a Compute Module 4: the controller inside the BCM2711.
 *
 * A Pi 4 has a USB chip on PCIe (VL805, bm_xhci.c). A Compute Module does not:
 * it has one USB 2 port, usually with a hub on it, and an xHCI controller for
 * it in the chip itself. This is the THEA1200's USB code (h6_usb.c: hubs,
 * plugging in and out, joysticks) on that controller. No USB sticks and no
 * USB sound here.
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */
#define CM4_USB
#include "h6_usb.c"

extern int  bm_xhci_take_reboot(void);
extern void bm_pi_reboot(void);

/* core 1, from bm_xhci.c. Returns if the controller does not start. */
void cm4_usb_main(uintptr_t regs, uintptr_t dma)
{
    dma_next = cm4_dma = dma;
    stick.gone = 1;                             /* leaves sticks alone */
    ctlbuf = dma_alloc(CTLBUF, 1024);
    struct hc *h = add_hc(&xhci_ops, regs);
    if (!h || !h->running) return;
    mdelay(300);
    h6_usb_poll();
    kprintf("[USB] ready: %u keyboard(s), %u mouse/mice, %u joystick(s)\n", bm_xhci_keyboards, bm_xhci_mice,
            !!pads[0].pipe + !!pads[1].pipe);
    for (;;) {
        h6_usb_poll();
        if (bm_xhci_take_reboot()) bm_pi_reboot();
        udelay(200);
    }
}
