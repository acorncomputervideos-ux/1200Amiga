/* h6_usb.c - USB on the THEA1200 (docs/THEA1200.md): keyboards, mice,
 * joysticks and gamepads, hubs, and a USB stick in place of the SD card.
 *
 * Everything is polled, nothing uses interrupts. Core 1 asks the devices and
 * looks for new ones; the stick is read and written by whichever core wants a
 * sector. One lock keeps them apart.
 *
 * Written from the USB 2.0, EHCI, OHCI, xHCI, HID and mass storage (bulk only)
 * specifications.
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */
#include <stdint.h>
#include <string.h>
#include "support.h"
#include "mmu.h"
#include "A64.h"
#ifdef CM4_USB                                  /* the Compute Module 4's own USB: cm4_usb.c */
#include "cm4_usb.h"
#else
#include "pi500.h"
#endif
#include "h6_usb.h"
#include "bm_mouse.h"
#include "h6_hidpad.h"

static int logged;
#define LOG(...) do { if (logged < 400) { logged++; kprintf(__VA_ARGS__); } } while (0)

/* ---- time, registers, memory --------------------------------------------- */

static uint64_t now(void) { uint64_t t; __asm__ volatile("isb; mrs %0, CNTPCT_EL0" : "=r"(t)); return t; }
static uint64_t hz(void)  { uint64_t f; __asm__ volatile("mrs %0, CNTFRQ_EL0" : "=r"(f)); return f; }
static void udelay(uint32_t us) { uint64_t e = now() + hz() * us / 1000000u + 1; while (now() < e) __asm__ volatile("yield"); }
static void mdelay(uint32_t ms) { udelay(ms * 1000u); }
static void barrier(void) { __asm__ volatile("dsb sy" ::: "memory"); }
/* registers and the controllers' structures are little endian, the kernel is not */
static uint32_t rd(uintptr_t a) { uint32_t v = *(volatile uint32_t *)a; barrier(); return __builtin_bswap32(v); }
static void     wr(uintptr_t a, uint32_t v) { barrier(); *(volatile uint32_t *)a = __builtin_bswap32(v); barrier(); }
static void     put(volatile uint32_t *p, uint32_t v) { *p = __builtin_bswap32(v); }
static uint32_t get(const volatile uint32_t *p) { return __builtin_bswap32(*p); }
static int wait_reg(uintptr_t a, uint32_t mask, uint32_t want, uint32_t ms)
{
    uint64_t end = now() + hz() * ms / 1000u;
    while ((rd(a) & mask) != want) { if (now() > end) return -1; udelay(20); }
    return 0;
}

/* The controllers read and write memory past the caches: a piece of memory
   mapped without cache. */
#ifndef CM4_USB
#define DMA_VA  (PI500_IO + 0x3e00000ul)
#endif
static uintptr_t dma_next, dma_free;
static uint32_t bus(const volatile void *p) { return (uint32_t)((uintptr_t)p - DMA_VA + H6_USB_DMA); }
static inline volatile uint32_t *from_bus(uint32_t a) { return (volatile uint32_t *)(DMA_VA + (a - H6_USB_DMA)); }
static volatile void *dma_alloc(uint32_t size, uint32_t align)
{
    uintptr_t a = (dma_next + align - 1u) & ~(uintptr_t)(align - 1u);
    if (a + size > DMA_VA + H6_USB_DMA_SIZE) { LOG("[USB] out of memory\n"); return 0; }
    dma_next = a + size;
    for (uint32_t i = 0; i < size; i += 4) *(volatile uint32_t *)(a + i) = 0;
    return (volatile void *)a;
}
/* 256 bytes that can be given back */
static volatile uint32_t *dma_block(void)
{
    volatile uint32_t *b;
    if (!dma_free) return dma_alloc(256, 256);
    b = (volatile uint32_t *)dma_free;
    dma_free = *(volatile uintptr_t *)b;
    for (unsigned i = 0; i < 64; i++) b[i] = 0;
    return b;
}
static void dma_unblock(volatile uint32_t *b) { *(volatile uintptr_t *)b = dma_free; dma_free = (uintptr_t)b; }

static struct dev devs[MAXDEV];
static struct hc  hcs[MAXHC];
static unsigned   nhc;
static volatile uint8_t *ctlbuf, *bulkbuf;
#define CTLBUF  1024u
#define BULKBUF 65536u

/* ---- requests ---------------------------------------------------------------- */

static int control(struct dev *d, uint8_t rt, uint8_t req, uint16_t val, uint16_t idx, uint16_t len, void *buf)
{
    const uint8_t s[8] = { rt, req, (uint8_t)val, (uint8_t)(val >> 8), (uint8_t)idx, (uint8_t)(idx >> 8), (uint8_t)len, (uint8_t)(len >> 8) };
    if (len > CTLBUF) return X_ERROR;
    if (!(rt & 0x80)) for (unsigned i = 0; i < len; i++) ctlbuf[i] = ((uint8_t *)buf)[i];
    barrier();
    int rc = d->hc->ops->control(d, s, ctlbuf, len);
    barrier();
    if (rt & 0x80) for (int i = 0; i < rc; i++) ((uint8_t *)buf)[i] = ctlbuf[i];
    return rc;
}
static void clear_halt(struct pipe *p)
{
    p->dev->hc->ops->unhalt(p);
    control(p->dev, 0x02, 1, 0, p->addr, 0, 0);
}

#ifndef CM4_USB
#include "h6_usb_ehci.h"
#include "h6_usb_ohci.h"
#endif
#include "h6_usb_xhci.h"
#ifdef CM4_USB
static struct hc *add_hc(const struct hc_ops *ops, uintptr_t phys);
#else
#include "h6_usb_board.h"
#endif

static struct hc *add_hc(const struct hc_ops *ops, uintptr_t phys)
{
    if (nhc == MAXHC) return 0;
    struct hc *h = &hcs[nhc++];
    h->ops = ops; h->base = H6_PHYS(phys);
    int rc = ops->start(h);
    h->running = !rc;
    kprintf("[USB] %s at %08x: %d socket(s)%s", ops->name, (uint32_t)phys, h->nports, rc ? "" : "\n");
    if (rc) kprintf(" - does not start (%d)\n", rc);
    return h;
}

/* ---- the stick (mass storage, bulk only) ---------------------------------------- */

static struct { struct pipe *in, *out; uint8_t itf, lun, gone; uint32_t sectors, tag; } stick;

static void stick_reset(void)
{
    control(stick.in->dev, 0x21, 0xff, 0, stick.itf, 0, 0);
    mdelay(5);
    clear_halt(stick.in); clear_halt(stick.out);
}
/* one SCSI command, data in bulkbuf. 0, 1: the stick says no, <0: no answer */
static int scsi(const uint8_t *cdb, unsigned n, uint32_t len, int in, uint32_t *got)
{
    const struct hc_ops *o = stick.in->dev->hc->ops;
    volatile uint8_t *c = bulkbuf + BULKBUF;                        /* command and status after the data */
    uint32_t tag = ++stick.tag;
    int rc;
    for (unsigned i = 0; i < 31; i++) c[i] = 0;
    c[0] = 'U'; c[1] = 'S'; c[2] = 'B'; c[3] = 'C';
    for (unsigned i = 0; i < 4; i++) { c[4 + i] = (uint8_t)(tag >> 8 * i); c[8 + i] = (uint8_t)(len >> 8 * i); }
    c[12] = in ? 0x80 : 0; c[13] = stick.lun; c[14] = (uint8_t)n;
    for (unsigned i = 0; i < n; i++) c[15 + i] = cdb[i];
    barrier();
    if (o->bulk(stick.out, c, 31) != 31) { stick_reset(); return -1; }
    if (got) *got = 0;
    if (len) {
        rc = o->bulk(in ? stick.in : stick.out, bulkbuf, len);
        if (rc == X_STALL) clear_halt(in ? stick.in : stick.out);
        else if (rc < 0) { stick_reset(); return -2; }
        else if (got) *got = (uint32_t)rc;
    }
    c += 64;
    c[0] = 0;
    rc = o->bulk(stick.in, c, 13);
    if (rc == X_STALL) { clear_halt(stick.in); rc = o->bulk(stick.in, c, 13); }
    barrier();
    if (rc != 13 || c[0] != 'U' || c[1] != 'S' || c[2] != 'B' || c[3] != 'S' ||
        (c[4] | c[5] << 8 | c[6] << 16 | (uint32_t)c[7] << 24) != tag || c[12] > 1) { stick_reset(); return -3; }
    return c[12];
}
static int stick_start(void)
{
    uint8_t cdb[16];
    uint32_t got;
    int rc = -1;
    uint64_t end = now() + hz() * 4;
    memset(cdb, 0, sizeof cdb); cdb[0] = 0x12; cdb[4] = 36;                             /* INQUIRY */
    if (scsi(cdb, 6, 36, 1, &got) || got < 32 || (bulkbuf[0] & 31)) return -1;          /* 0: a disk */
    char name[25];
    for (unsigned i = 0; i < 24; i++) { char ch = (char)bulkbuf[8 + i]; name[i] = ch >= ' ' && ch < 127 ? ch : ' '; }
    name[24] = 0;
    do {
        memset(cdb, 0, sizeof cdb);                                                     /* TEST UNIT READY */
        rc = scsi(cdb, 6, 0, 0, 0);
        if (!rc) break;
        cdb[0] = 3; cdb[4] = 18;                                                        /* REQUEST SENSE */
        scsi(cdb, 6, 18, 1, 0);
        if ((bulkbuf[2] & 15) == 2 && bulkbuf[12] == 0x3a) return -2;                   /* a card reader without a card */
        mdelay(100);
    } while (now() < end);
    if (rc) return -3;
    memset(cdb, 0, sizeof cdb); cdb[0] = 0x25;                                          /* READ CAPACITY */
    if (scsi(cdb, 10, 8, 1, &got) || got != 8) return -4;
    volatile uint8_t *b = bulkbuf;
    uint32_t last = (uint32_t)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3], size = (uint32_t)b[4] << 24 | b[5] << 16 | b[6] << 8 | b[7];
    if (size != 512u || last == 0xffffffffu) { kprintf("[USB] stick \"%s\": blocks of %u bytes - not supported\n", name, size); return -5; }
    stick.sectors = last + 1u;
    kprintf("[USB] stick \"%s\", %u MB\n", name, stick.sectors / 2048u);
    return 0;
}

/* ---- keyboards, mice, joysticks -------------------------------------------------- */

enum { K_NONE, K_KEYS, K_MOUSE, K_PAD };
static struct padstate { struct hidpad p; struct pipe *pipe; uint32_t state; } pads[2];
static struct mousestate { struct bm_mouse m; uint8_t used, odd; } mice[4];

extern void frf_native_usb_keyboard_boot_report(const uint8_t report[8]);
extern void aga_virtual_mouse_update(int dx, int dy, unsigned buttons);
extern int  frf_vcia_wheel_pair(uint8_t code);
extern void aga_virtual_joy_set(int port, uint16_t joydat, int fire);
extern void aga_virtual_pad_auto(int port, int held);
extern void aga_virtual_pad_buttons(int port, uint32_t buttons);
extern uint32_t bm_pad_map(uint32_t raw, int first, int *up, int *autof);
extern volatile int bm_pad_port1;
extern volatile uint8_t frf_usb_mouse_seen, frf_usb_mouse_buttons, frf_usb_mouse_present, bm_xhci_keyboards, bm_xhci_mice;

static void pad_show(unsigned n)
{   /* the first one is in the Amiga's joystick port (2), as on the Pi */
    uint32_t s = pads[n].state;
    int l = !!(s & PAD_LEFT), r = !!(s & PAD_RIGHT), u = !!(s & PAD_UP), d = !!(s & PAD_DOWN), jump = 0, autof = 0;
    uint32_t b = bm_pad_map(s & 0x1fffu, n == 0, &jump, &autof);
    int port = (n == 0) ^ !!bm_pad_port1;
    if (jump) { u = 1; d = 0; }
    aga_virtual_joy_set(port, (uint16_t)((l ? 0x200u : 0) | (l ^ u ? 0x100u : 0) | (r ? 2u : 0) | (r ^ d ? 1u : 0)), (b & 1u) != 0);
    aga_virtual_pad_auto(port, autof);
    aga_virtual_pad_buttons(port, b);
}
static void report(struct pipe *p, uint32_t n)
{
    uint8_t b[64];
    if (n > 64u) n = 64u;
    for (uint32_t i = 0; i < n; i++) b[i] = p->buf[i];
    if (p->seen < 2) {                                              /* the first ones into the log */
        p->seen++;
        LOG("[USB] %04x:%04x report, %u bytes: %02x %02x %02x %02x %02x %02x %02x %02x\n", p->dev->vid, p->dev->pid, n,
            b[0], n > 1 ? b[1] : 0, n > 2 ? b[2] : 0, n > 3 ? b[3] : 0, n > 4 ? b[4] : 0, n > 5 ? b[5] : 0, n > 6 ? b[6] : 0, n > 7 ? b[7] : 0);
    }
    if (p->kind == K_KEYS && n >= 8) frf_native_usb_keyboard_boot_report(b);
    else if (p->kind == K_PAD) {
        struct padstate *s = p->user;
        if (hidpad_read(&s->p, b, n, &s->state)) pad_show((unsigned)(s - pads));
    } else if (p->kind == K_MOUSE) {
        struct mousestate *m = p->user;
        int o[4] = { b[0] & 7, (int8_t)b[1], (int8_t)b[2], 0 };
        if (m && m->m.ok) {
            if (!bm_mouse_read(&m->m, b, n, o)) {
                /* some keep to the short boot reports whatever they are asked for */
                if ((n == 3 || n == 4) && n < m->m.need && ++m->odd >= 3) m->m.ok = 0;
                return;
            }
            m->odd = 0;
        } else if (n < 3) return;
        aga_virtual_mouse_update(o[1], o[2], (unsigned)o[0]);
        frf_usb_mouse_seen = 1; frf_usb_mouse_buttons = (uint8_t)o[0];
        for (int k = o[3] < 0 ? -o[3] : o[3], i = 0; i < k && i < 8 && frf_vcia_wheel_pair(bm_wheel_key(o[3])); i++) { }
    }
}
static void forget_input(struct pipe *p)
{
    if (p->kind == K_KEYS) {
        static const uint8_t none[8];
        frf_native_usb_keyboard_boot_report(none);
        bm_xhci_keyboards--;
    } else if (p->kind == K_MOUSE) {
        if (p->user) ((struct mousestate *)p->user)->used = 0;
        aga_virtual_mouse_update(0, 0, 0);
        frf_usb_mouse_present = --bm_xhci_mice != 0;
    } else if (p->kind == K_PAD) {
        struct padstate *s = p->user;
        s->state = 0;
        pad_show((unsigned)(s - pads));
        s->pipe = 0;
    }
}

/* ---- devices ----------------------------------------------------------------------- */

static void remove_dev(struct dev *d)
{
    for (unsigned i = 0; i < MAXDEV; i++) if (devs[i].used && devs[i].parent == d) remove_dev(&devs[i]);
    for (unsigned i = 0; i < MAXPIPE; i++) {
        if (d->pipe[i].used && d->pipe[i].kind) forget_input(&d->pipe[i]);
        if (stick.in == &d->pipe[i] || stick.out == &d->pipe[i]) {
            /* never back into use: the file system in memory belongs to that
               stick as it was, and another one could be in its place */
            stick.in = stick.out = 0; stick.gone = 1;
            if (stick.sectors) kprintf("[USB] the stick is gone - switch off and on to use one again\n");
            stick.sectors = 0;
        }
    }
    LOG("[USB] %04x:%04x removed\n", d->vid, d->pid);
    d->hc->ops->close(d);
    for (unsigned i = 0; i < MAXPIPE; i++) if (d->pipe[i].buf) dma_unblock((volatile uint32_t *)(uintptr_t)d->pipe[i].buf);
    volatile uint32_t *in = d->in, *out = d->out, *r = d->ep0.r.t;
    memset(d, 0, sizeof *d);
    d->in = in; d->out = out; d->ep0.r.t = r;                       /* stay with this place */
}

static int hid_setup(struct dev *d, struct pipe *p, uint8_t sub, uint8_t proto, uint32_t rlen, uint8_t *tmp)
{
    int have = 0;
    if (sub == 1 && proto == 1) {
        control(d, 0x21, 0x0b, 0, p->itf, 0, 0);                    /* boot protocol, reports on change only */
        control(d, 0x21, 0x0a, 0, p->itf, 0, 0);
        p->kind = K_KEYS;
        bm_xhci_keyboards++;
        return 1;
    }
    if (rlen && rlen <= CTLBUF) have = control(d, 0x81, 6, 0x2200, p->itf, (uint16_t)rlen, tmp);
    if (have > 0) for (unsigned i = 0; i < 2 && proto == 0; i++) {
        if (pads[i].pipe || !hidpad_parse(&pads[i].p, tmp, (uint32_t)have)) continue;
        control(d, 0x21, 0x0a, 0, p->itf, 0, 0);
        pads[i].pipe = p; pads[i].state = 0;
        p->kind = K_PAD; p->user = &pads[i];
        return 1;
    }
    struct bm_mouse m;
    int wheel = have > 0 && bm_mouse_parse(&m, tmp, (uint32_t)have) && m.need <= p->mps;
    if (!wheel && !(sub == 1 && proto == 2)) return 0;
    for (unsigned i = 0; i < 4; i++) if (wheel && !mice[i].used) {
        if (sub == 1 && control(d, 0x21, 0x0b, 1, p->itf, 0, 0) < 0) break;     /* it stays a boot mouse */
        mice[i] = (struct mousestate){ m, 1, 0 };
        p->user = &mice[i];
        break;
    }
    if (!p->user) control(d, 0x21, 0x0b, 0, p->itf, 0, 0);
    p->kind = K_MOUSE;
    bm_xhci_mice++; frf_usb_mouse_present = 1;
    return 1;
}

static int hub_status(struct dev *d, unsigned port, uint32_t *st)
{
    uint8_t b[4];
    if (control(d, 0xa3, 0, 0, (uint16_t)port, 4, b) != 4) return -1;
    *st = b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24;
    return 0;
}
static int hub_setup(struct dev *d)
{
    uint8_t b[16];
    int super = d->speed == SP_SUPER;
    if (control(d, 0xa0, 6, super ? 0x2a00 : 0x2900, 0, super ? 12 : 9, b) < 7) return -1;
    d->nports = b[2] > 15 ? 15 : b[2];
    if (d->hc->ops->hub(d)) return -2;
    if (super) control(d, 0x20, 12, d->depth, 0, 0, 0);             /* SET_HUB_DEPTH */
    for (unsigned p = 1; p <= d->nports; p++) control(d, 0x23, 3, 8, (uint16_t)p, 0, 0);
    mdelay(b[5] * 2u + 100u);
    LOG("[USB] hub with %u ports\n", d->nports);
    return 0;
}

/* a device on a port that has just been reset */
static struct dev *new_dev(struct hc *h, struct dev *parent, unsigned port, int speed)
{
    static uint8_t cfg[CTLBUF];
    uint8_t b[18];
    struct dev *d = 0;
    for (unsigned i = 0; i < MAXDEV && !d; i++) if (!devs[i].used) d = &devs[i];
    if (!d) { LOG("[USB] too many devices\n"); return 0; }
    d->used = 1; d->hc = h; d->parent = parent; d->port = (uint8_t)port; d->speed = (uint8_t)speed;
    d->addr = (uint8_t)(d - devs + 1);
    d->rootport = (uint8_t)port;
    if (parent) {
        d->depth = (uint8_t)(parent->depth + 1); d->rootport = parent->rootport;
        d->route = parent->route | port << 4 * parent->depth;
        if (speed < SP_HIGH) {                                      /* the nearest fast hub above translates */
            if (parent->speed == SP_HIGH) { d->tt_addr = parent->addr; d->tt_slot = parent->slot; d->tt_port = (uint8_t)port; }
            else { d->tt_addr = parent->tt_addr; d->tt_slot = parent->tt_slot; d->tt_port = parent->tt_port; }
        }
    }
    d->mps0 = speed == SP_SUPER ? 512 : speed == SP_HIGH ? 64 : 8;
    const char *step = "address";
    if (h->ops->address(d)) goto fail;
    mdelay(10);
    step = "descriptor";
    if (control(d, 0x80, 6, 0x0100, 0, 8, b) < 8) goto fail;
    if (speed == SP_FULL && b[7] != d->mps0 && b[7] >= 8 && b[7] <= 64) {
        d->mps0 = b[7];
        if (h->ops->mps0(d)) goto fail;
    }
    if (control(d, 0x80, 6, 0x0100, 0, 18, b) < 18) goto fail;
    d->class_ = b[4]; d->vid = (uint16_t)(b[8] | b[9] << 8); d->pid = (uint16_t)(b[10] | b[11] << 8);
    step = "configuration";
    if (control(d, 0x80, 6, 0x0200, 0, 9, cfg) < 9) goto fail;
    uint32_t total = cfg[2] | (uint32_t)cfg[3] << 8;
    if (total > CTLBUF) total = CTLBUF;
    int have = control(d, 0x80, 6, 0x0200, 0, (uint16_t)total, cfg);
    if (have < 9) goto fail;
    total = (uint32_t)have;
    d->cfg = cfg[5];
    if (control(d, 0x00, 9, d->cfg, 0, 0, 0) < 0) goto fail;
    LOG("[USB] %s port %u%s: %04x:%04x, %s speed\n", h->ops->name, port, parent ? " of a hub" : "", d->vid, d->pid,
        speed == SP_LOW ? "low" : speed == SP_FULL ? "full" : speed == SP_HIGH ? "high" : "super");
    if (d->class_ == 9) {
        step = "hub";
        if (d->depth >= 5 || hub_setup(d)) goto fail;
        return d;
    }

    /* the interfaces we know, and their endpoints */
    struct { uint8_t sub, proto; uint16_t rlen; } hid[MAXPIPE] = { { 0, 0, 0 } };
    unsigned np = 0;
    int kind = 0, itf = 0, min = -1, mout = -1;
    uint8_t sub = 0, proto = 0;
    uint16_t rlen = 0;
    for (uint32_t o = 0; o + 2 <= total && cfg[o] >= 2 && o + cfg[o] <= total; o += cfg[o]) {
        const uint8_t *x = cfg + o;
        if (x[1] == 4 && x[0] >= 9) {
            itf = x[2]; sub = x[6]; proto = x[7]; rlen = 0;
            kind = x[3] ? 0 : x[5] == 3 ? 3 : x[5] == 8 && x[6] == 6 && x[7] == 0x50 && min < 0 ? 8 : 0;
        } else if (x[1] == 0x21 && x[0] >= 9 && x[6] == 0x22) rlen = (uint16_t)(x[7] | x[8] << 8);
        else if (x[1] == 5 && x[0] >= 7 && kind && np < MAXPIPE) {
            unsigned type = x[3] & 3, in = x[2] >> 7;
            if (kind == 3 ? !(type == EP_INTR && in) : type != EP_BULK || (in ? min : mout) >= 0) continue;
            struct pipe *p = &d->pipe[np];
            p->dev = d; p->used = 1; p->addr = x[2]; p->type = (uint8_t)type; p->interval = x[6]; p->itf = (uint8_t)itf;
            p->mps = (uint16_t)((x[4] | x[5] << 8) & 0x7ff);
            if (kind == 3) {
                hid[np].sub = sub; hid[np].proto = proto; hid[np].rlen = rlen;
                if (p->mps > 64) p->mps = 64;                       /* more than anything here reads */
                kind = 0;
            } else { if (in) min = (int)np; else mout = (int)np; stick.itf = stick.in ? stick.itf : (uint8_t)itf; }
            np++;
        }
    }
    step = "endpoints";
    if (h->ops->open(d)) goto fail;
    if (min >= 0 && mout >= 0 && !stick.in && !stick.gone) {
        stick.in = &d->pipe[min]; stick.out = &d->pipe[mout];
        int rc = stick_start();
        if (rc) { LOG("[USB] storage does not answer as a disk (%d)\n", rc); stick.in = stick.out = 0; stick.sectors = 0; }
    }
    for (unsigned i = 0; i < np; i++) {
        struct pipe *p = &d->pipe[i];
        if (p->type != EP_INTR || !hid_setup(d, p, hid[i].sub, hid[i].proto, hid[i].rlen, cfg)) continue;
        if (!p->buf) p->buf = (volatile uint8_t *)dma_block();
        if (!p->buf) goto fail;
        LOG("[USB]   %s\n", p->kind == K_KEYS ? "keyboard" : p->kind == K_MOUSE ? p->user ? "mouse with wheel" : "mouse" : "joystick");
        h->ops->queue(p);
        p->queued = 1;
    }
    return d;
fail:
    LOG("[USB] %s port %u%s, speed %d: no %s\n", h->ops->name, port, parent ? " of a hub" : "", speed, step);
    remove_dev(d);
    return 0;
}

static void drop(struct hc *h, struct dev *parent, unsigned port)
{
    for (unsigned i = 0; i < MAXDEV; i++)
        if (devs[i].used && devs[i].hc == h && devs[i].parent == parent && devs[i].port == port) remove_dev(&devs[i]);
}
/* All ports once: devices gone, devices new. 1: something new */
static int scan(void)
{
    int found = 0;
    for (unsigned n = 0; n < nhc; n++) {
        struct hc *h = &hcs[n];
        if (!h->running) continue;
        for (unsigned p = 1; p <= h->nports; p++) {
            int on = h->ops->port(h, p);
            if (!on && h->have >> p & 1u) { drop(h, 0, p); h->have &= ~(1u << p); }
            if (!on || h->have >> p & 1u) continue;
            mdelay(100);                                            /* the plug is still moving */
            int s = -1;
            for (int t = 0; t < 3 && s < 0; t++) s = h->ops->reset(h, p);
            if (!s) continue;                                       /* the companion's, further on in this loop */
            h->have |= 1u << p;
            for (int t = 0; t < 2 && s > 0; t++) {
                if (new_dev(h, 0, p, s)) { found = 1; break; }
                s = h->ops->reset(h, p);
            }
        }
    }
    for (unsigned i = 0; i < MAXDEV; i++) {
        struct dev *d = &devs[i];
        uint32_t st;
        if (!d->used || !d->nports) continue;
        for (unsigned p = 1; d->used && p <= d->nports; p++) {
            int super = d->speed == SP_SUPER;
            if (hub_status(d, p, &st)) break;
            int changed = st >> 16 & 1u;
            if (changed) control(d, 0x23, 1, 16, (uint16_t)p, 0, 0);
            if ((!(st & 1u) || changed) && d->have >> p & 1u) { drop(d->hc, d, p); d->have &= ~(1u << p); }
            if (!(st & 1u) || d->have >> p & 1u) continue;
            d->have |= 1u << p;
            mdelay(100);
            for (int t = 0; t < 2; t++) {
                control(d, 0x23, 3, 4, (uint16_t)p, 0, 0);          /* reset the port */
                uint64_t end = now() + hz() / 2;
                do mdelay(10); while (!hub_status(d, p, &st) && !(st >> 20 & 1u) && now() < end);
                control(d, 0x23, 1, 20, (uint16_t)p, 0, 0);
                control(d, 0x23, 1, 16, (uint16_t)p, 0, 0);
                mdelay(20);
                if (hub_status(d, p, &st) || !(st & 2u)) continue;
                if (new_dev(d->hc, d, p, super ? SP_SUPER : st & 1u << 9 ? SP_LOW : st & 1u << 10 ? SP_HIGH : SP_FULL)) { found = 1; break; }
            }
        }
    }
    return found;
}

/* ---- for the others -------------------------------------------------------------------- */

static volatile uint32_t lock_word;
static void lock(void)   { while (__atomic_exchange_n(&lock_word, 1u, __ATOMIC_ACQUIRE)) __asm__ volatile("yield"); }
static void unlock(void) { __atomic_store_n(&lock_word, 0u, __ATOMIC_RELEASE); }

#ifndef CM4_USB
/* At the start, before the settings are read: everything that is plugged in.
   A stick may take a moment. */
void h6_usb_start(void)
{
    static int started;
    if (started) return;
    started = 1;
    lock();
    arm_flush_cache(H6_PHYS(H6_USB_DMA), H6_USB_DMA_SIZE);
    mmu_map(H6_USB_DMA, DMA_VA, H6_USB_DMA_SIZE, MMU_ACCESS | MMU_ISHARE | MMU_ATTR_UNCACHED, 0);
    dma_next = DMA_VA;
    bulkbuf = dma_alloc(BULKBUF + 128u, BULKBUF);                   /* does not cross 64 KB */
    ctlbuf = dma_alloc(CTLBUF, 1024);
    board_up();
    mdelay(300);
    uint64_t end = now() + hz() * 2;
    do scan(); while (!stick.sectors && now() < end);
    kprintf("[USB] %u keyboard(s), %u mouse/mice, %u joystick(s), %s\n", bm_xhci_keyboards, bm_xhci_mice,
            !!pads[0].pipe + !!pads[1].pipe, stick.sectors ? "a stick" : "no stick");
    unlock();
}
#endif

/* core 1, often */
void h6_usb_poll(void)
{
    static uint64_t next;
    lock();
    for (unsigned i = 0; i < MAXDEV; i++) {
        if (!devs[i].used) continue;
        for (unsigned k = 0; k < MAXPIPE; k++) {
            struct pipe *p = &devs[i].pipe[k];
            if (!p->used || !p->queued) continue;
            int n = devs[i].hc->ops->poll(p);
            if (n == X_NONE) continue;
            barrier();
            if (n > 0) report(p, (uint32_t)n);
            if (n < 0) {
                /* pulled out, most likely: the next look at the ports tells */
                LOG("[USB] %04x:%04x: a report failed\n", devs[i].vid, devs[i].pid);
                clear_halt(p);
            }
            devs[i].hc->ops->queue(p);
        }
    }
    if (now() > next) { scan(); next = now() + hz() / 2; }
    unlock();
}

#ifndef CM4_USB
uint32_t h6_usb_sectors(void) { return stick.sectors; }
int h6_usb_xfer(uint32_t lba, uint32_t count, uint8_t *buf, int is_read)
{
    int rc = 0;
    while (count && !rc) {
        uint32_t k = count > BULKBUF / 512u ? BULKBUF / 512u : count;
        lock();
        for (int t = 0; t < 3; t++) {
            uint32_t got = 0;
            const uint8_t cdb[10] = { is_read ? 0x28 : 0x2a, 0, (uint8_t)(lba >> 24), (uint8_t)(lba >> 16), (uint8_t)(lba >> 8), (uint8_t)lba,
                                      0, (uint8_t)(k >> 8), (uint8_t)k, 0 };
            if (!stick.in || lba >= stick.sectors || k > stick.sectors - lba) { rc = -1; break; }
            if (!is_read) memcpy((void *)bulkbuf, buf, k * 512u);
            rc = scsi(cdb, 10, k * 512u, is_read, &got);
            if (!rc && got != k * 512u) rc = -4;
            if (!rc) { if (is_read) memcpy(buf, (const void *)bulkbuf, k * 512u); break; }
            LOG("[USB] stick: sector %u, %s: %d\n", lba, is_read ? "read" : "write", rc);
            uint8_t sense[6] = { 3, 0, 0, 0, 18, 0 };
            if (rc == 1) scsi(sense, 6, 18, 1, 0);
        }
        unlock();
        lba += k; count -= k; buf += k * 512u;
    }
    return rc;
}
#endif
