/* h6_usb_board.h - where the USB controllers are, part of h6_usb.c.
 *
 * H6: two USB 2 sockets (each EHCI with an OHCI companion) and one USB 3.
 * Clocks, resets and PHY settings after Linux ccu-sun50i-h6.c,
 * phy-sun4i-usb.c, phy-sun50i-usb3.c and sun50i-h6.dtsi; power pin PL5 from
 * a THEA1200 boot log ("request ohci0-controller gpio:357").
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */
static struct hc *add_hc(const struct hc_ops *ops, uintptr_t phys);

#ifdef H6_QEMU
/* QEMU's "virt" has no USB of its own: controllers on its PCI bus, without a
   BIOS, so their addresses are given here. Needs "highmem=off". */
#define ECAM   0x3f000000ul
static int board_up(void)
{
    uint32_t next = 0x10000000u;
    for (int pass = 0; pass < 3; pass++)                /* EHCI before OHCI: it hands ports over */
        for (unsigned dev = 0; dev < 32; dev++)
            for (unsigned fn = 0; fn < 8; fn++) {
                uintptr_t c = H6_PHYS(ECAM + (dev << 15) + (fn << 12));
                if (rd(c) == 0xffffffffu) continue;
                uint32_t cls = rd(c + 8) >> 8;
                const struct hc_ops *ops = cls == 0x0c0320u ? &ehci_ops : cls == 0x0c0310u ? &ohci_ops : cls == 0x0c0330u ? &xhci_ops : 0;
                if (ops != (pass == 0 ? &ehci_ops : pass == 1 ? &ohci_ops : &xhci_ops)) continue;
                wr(c + 0x10, next);
                if (rd(c + 0x10) & 4u) wr(c + 0x14, 0);
                wr(c + 4, (rd(c + 4) & 0xffffu) | 6u);  /* memory, master */
                add_hc(ops, next);
                next += 0x10000u;
            }
    return 0;
}
void h6_usb_quiet(void) { }
#else
#define CCU    H6_PHYS(H6_CCU)
#define R_PIO  H6_PHYS(0x07022000ul)
#define PHY    H6_PHYS(0x05100400ul)
#define PHY3   H6_PHYS(0x05210000ul)
#define DWC    H6_PHYS(0x05200000ul)
static void set(uintptr_t a, uint32_t bits)   { wr(a, rd(a) | bits); }
static void clear(uintptr_t a, uint32_t bits) { wr(a, rd(a) & ~bits); }

/* First thing at the start: U-Boot's "usb start" may have left controllers
   that still write to memory which is ours now. All into reset. */
void h6_usb_quiet(void) { clear(CCU + 0xa8c, 0x1ff0000u); }

/* the DWC3 around the USB 3 controller: into host mode */
static int dwc3_up(void)
{
    uint32_t id = rd(DWC + 0xc120);
    LOG("[USB] DWC3 core %08x, control %08x\n", id, rd(DWC + 0xc110));
    if (id >> 16 != 0x5533u) return -1;
    set(DWC + 0xc110, 1u << 11);                        /* core soft reset, held over the PHYs' */
    set(DWC + 0xc2c0, 1u << 31); set(DWC + 0xc200, 1u << 31);
    mdelay(100);
    clear(DWC + 0xc2c0, 1u << 31); clear(DWC + 0xc200, 1u << 31);
    mdelay(100);
    clear(DWC + 0xc110, 1u << 11);
    clear(DWC + 0xc2c0, 1u << 17);                      /* no PHY suspend */
    clear(DWC + 0xc200, 1u << 6);
    wr(DWC + 0xc110, (rd(DWC + 0xc110) & ~(3u << 12 | 3u << 4 | 1u << 3)) | 1u << 12);   /* host */
    mdelay(10);
    return 0;
}
static int board_up(void)
{
    /* power for the socket at USB 0: PL5 high */
    wr(R_PIO, (rd(R_PIO) & ~(7u << 20)) | 1u << 20);
    set(R_PIO + 0x10, 1u << 5);
    /* PHYs: clock, out of reset; OHCI: 12 MHz */
    static const uint16_t phy[] = { 0xa70, 0xa7c };
    for (int i = 0; i < 2; i++) {
        clear(CCU + phy[i], 3u << 24 | 1u << 30);
        set(CCU + phy[i], 1u << 31 | 1u << 29);
        udelay(100);
        set(CCU + phy[i], 1u << 30);
    }
    clear(CCU + 0xa74, 1u << 30);
    set(CCU + 0xa74, 1u << 29);
    udelay(100);
    set(CCU + 0xa74, 1u << 30);
    /* the controllers: clock, out of reset */
    clear(CCU + 0xa8c, 0x1ff0000u);
    udelay(100);
    const uint32_t units = 1u << 0 | 1u << 3 | 1u << 4 | 1u << 5 | 1u << 7;
    set(CCU + 0xa8c, units);
    set(CCU + 0xa8c, units << 16);
    mdelay(1);
    LOG("[USB] clocks %08x %08x %08x %08x\n", rd(CCU + 0xa70), rd(CCU + 0xa74), rd(CCU + 0xa7c), rd(CCU + 0xa8c));
    wr(PHY + 0x10, (rd(PHY + 0x10) | 1u << 5) & ~(1u << 3));    /* PHY 0 on */
    set(PHY, 3u << 16 | 3u << 12 | 2u << 14);                   /* pull-ups, VBUS there, ID low: a host */
    clear(PHY, 1u << 14);
    clear(PHY + 0x20, 1u);                                      /* PHY 0 to EHCI/OHCI, not to the OTG unit */
    set(H6_PHYS(0x05101800ul), 0x701u);
    set(H6_PHYS(0x05311800ul), 0x701u);
    mdelay(1);
    add_hc(&ehci_ops, 0x05101000ul);
    add_hc(&ehci_ops, 0x05311000ul);
    add_hc(&ohci_ops, 0x05101400ul);
    add_hc(&ohci_ops, 0x05311400ul);
    /* the USB 3 PHY, with the vendor's tuning values as in Linux */
    set(PHY3 + 0x20, 3u << 1 | 1u << 24 | 1u << 26);
    set(PHY3 + 0x14, 1u << 6);
    set(PHY3, 3u << 12);
    wr(PHY3 + 0x18, 0x0047fc87u);
    wr(PHY3 + 0x1c, (rd(PHY3 + 0x1c) & ~0x1ffffffu) | 7u | 7u << 3 | 0x55u << 6 | 0x20u << 13 | 0x15u << 19);
    mdelay(1);
    if (!dwc3_up()) add_hc(&xhci_ops, 0x05200000ul);
    return 0;
}
#endif
