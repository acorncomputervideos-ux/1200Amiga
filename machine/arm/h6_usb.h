/* h6_usb.h - USB on the THEA1200: what the parts of h6_usb.c share.
 *
 * h6_usb.c         devices, hubs, keyboard, mouse, joystick, stick
 * h6_usb_ehci.h    USB 2 controller, high speed (480 Mbit/s)
 * h6_usb_ohci.h    its companion for low and full speed
 * h6_usb_xhci.h    the USB 3 controller
 * h6_usb_board.h   clocks, PHYs and addresses of the H6 - or QEMU's PCI
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef H6_USB_H
#define H6_USB_H
#include <stdint.h>

enum { SP_FULL = 1, SP_LOW = 2, SP_HIGH = 3, SP_SUPER = 4 };        /* xHCI's numbers */
enum { EP_CTRL = 0, EP_BULK = 2, EP_INTR = 3 };
#define X_ERROR (-1)
#define X_STALL (-2)
#define X_NONE  (-3)

#define MAXHC   5u
#define MAXDEV  16u
#define MAXPIPE 4u                              /* per device, besides endpoint 0 */

struct hc;
struct ring { volatile uint32_t *t; uint32_t i, cycle; };
struct pipe {
    struct dev *dev;
    uint8_t  used, addr, type, interval, toggle, dci, queued, group;
    uint16_t mps;
    volatile uint8_t *buf;                      /* interrupt IN: the report */
    volatile uint32_t *q;                       /* EHCI: queue head, OHCI: endpoint descriptor */
    struct ring r;                              /* xHCI */
    volatile uint8_t done, code; volatile uint32_t left; uint32_t want;
    /* what it is for */
    uint8_t kind, itf, seen;
    void *user;
};
struct dev {
    uint8_t used, addr, speed, depth, port, rootport, slot;
    uint8_t class_, cfg, nports;                /* nports: a hub */
    uint8_t tt_addr, tt_port, tt_slot;          /* the high speed hub above a slow device */
    uint16_t mps0, vid, pid;
    uint32_t route, have;                       /* have: hub ports with a device or given up on */
    struct dev *parent;
    struct hc *hc;
    struct pipe ep0, pipe[MAXPIPE];
    volatile uint32_t *in, *out;                /* xHCI contexts */
};
struct hc_ops {
    const char *name;
    int  (*start)(struct hc *);
    int  (*port)(struct hc *, unsigned p);                      /* connected? */
    int  (*reset)(struct hc *, unsigned p);                     /* the speed; 0: not for this controller */
    int  (*address)(struct dev *);                              /* 0: device has an address (dev->addr) */
    int  (*mps0)(struct dev *);                                 /* dev->mps0 changed */
    int  (*hub)(struct dev *);                                  /* the device is a hub with dev->nports */
    int  (*open)(struct dev *);                                 /* all pipes with .used, once */
    int  (*control)(struct dev *, const uint8_t setup[8], volatile uint8_t *buf, uint32_t len);
    int  (*bulk)(struct pipe *, volatile uint8_t *buf, uint32_t len);
    void (*queue)(struct pipe *);                               /* interrupt IN: ask for one report */
    int  (*poll)(struct pipe *);                                /* bytes, X_NONE, X_ERROR */
    void (*unhalt)(struct pipe *);                              /* before CLEAR_FEATURE */
    void (*close)(struct dev *);
};
struct hc {
    const struct hc_ops *ops;
    uintptr_t base, op, rt, db;                 /* kernel addresses */
    uint32_t nports, have, csz;
    uint8_t running, failed;
    /* EHCI, OHCI */
    volatile uint32_t *frames, *head, *work, *td, *stop, *chain[8];
    /* xHCI */
    volatile uint64_t *dcbaa;
    struct ring cmd, evt;
    volatile uint32_t cmd_done, cmd_code, cmd_slot;
};
#endif
