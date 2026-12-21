/* h6_usb_ohci.h - USB 1.1 host controller (OHCI 1.0a), part of h6_usb.c: low
 * and full speed devices straight on a socket.
 *
 * SPDX-License-Identifier: MIT
 */
#define OH_PORT(p)  (0x54u + 4u * ((p) - 1u))
#define OTD_DI      (7u << 21)
#define OTD_CC      (15u << 28)

static int ohci_start(struct hc *h)
{
    uintptr_t b = h->op = h->base;
    if ((rd(b) & 0xffu) != 0x10u) return -1;
    if (rd(b + 4) & 1u << 8) {                  /* a BIOS has it */
        wr(b + 8, 8u);
        wait_reg(b + 4, 1u << 8, 0, 200);
    }
    wr(b + 0x14, 0xffffffffu);
    wr(b + 4, 0);                               /* bus reset */
    mdelay(50);
    wr(b + 8, 1u);
    if (wait_reg(b + 8, 1u, 0, 5)) return -2;
    h->frames = dma_alloc(256, 256);
    h->head = dma_alloc(32, 32);                /* control */
    h->work = dma_alloc(32, 32);                /* bulk */
    h->td   = dma_alloc(5 * 32, 32);            /* the last one: 8 bytes of setup */
    if (!h->td) return -4;
    put(&h->head[0], 1u << 14); put(&h->work[0], 1u << 14);
    for (unsigned g = 0; g < 8; g++) {
        h->chain[g] = dma_alloc(32, 32);
        if (!h->chain[g]) return -4;
        put(&h->chain[g][0], 1u << 14);
    }
    for (unsigned i = 0; i < 32; i++) put(&h->frames[i], bus(h->chain[i & 7]));
    /* within 2 ms after the reset, or it sleeps: that is what the write below ends */
    wr(b + 0x18, bus(h->frames));
    wr(b + 0x20, bus(h->head)); wr(b + 0x24, 0);
    wr(b + 0x28, bus(h->work)); wr(b + 0x2c, 0);
    uint32_t fit = ~rd(b + 0x34) & 1u << 31;
    wr(b + 0x34, 0x2edfu | ((0x2edfu - 210u) * 6u / 7u) << 16 | fit);
    wr(b + 0x40, 0x2edfu * 9u / 10u);
    wr(b + 4, 2u << 6 | 1u << 5 | 1u << 4 | 1u << 2 | 3u);
    h->nports = rd(b + 0x48) & 0xffu;
    if (h->nports > 15u) h->nports = 15u;
    wr(b + 0x50, 1u << 16);                     /* power on */
    for (unsigned p = 1; p <= h->nports; p++) wr(b + OH_PORT(p), 1u << 8);
    return h->nports ? 0 : -3;
}
static int ohci_port(struct hc *h, unsigned p) { return rd(h->base + OH_PORT(p)) & 1u; }
static int ohci_reset(struct hc *h, unsigned p)
{
    uintptr_t a = h->base + OH_PORT(p);
    for (int i = 0; i < 5; i++) {               /* one takes 10 ms, a device wants 50 */
        wr(a, 1u << 4);
        if (wait_reg(a, 1u << 20, 1u << 20, 100)) return -1;
        wr(a, 1u << 20);
    }
    mdelay(3);
    uint32_t v = rd(a);
    wr(a, 0x1f0000u);
    if (!(v & 1u) || !(v & 2u)) return -1;
    return v & 1u << 9 ? SP_LOW : SP_FULL;
}
static uint32_t ohci_ed0(struct dev *d, uint32_t ep, uint32_t mps)
{
    return d->addr | (ep & 15u) << 7 | (d->speed == SP_LOW ? 1u << 13 : 0) | mps << 16;
}
static void ohci_td(volatile uint32_t *t, uint32_t dp, uint32_t toggle, uint32_t at, uint32_t len)
{
    put(&t[0], OTD_CC | OTD_DI | 1u << 18 | dp << 19 | toggle << 24);
    put(&t[1], len ? at : 0); put(&t[3], len ? at + len - 1u : 0);
    put(&t[2], bus(t + 8));
}
/* n TDs on the endpoint descriptor q (a list of its own: kick) */
static int ohci_run(struct hc *h, volatile uint32_t *q, uint32_t w0, unsigned n, uint32_t toggle, uint32_t kick, uint32_t ms)
{
    uint32_t tail = bus(h->td + 8 * n);
    put(&q[1], tail); put(&q[2], bus(h->td) | toggle << 1);
    barrier();
    put(&q[0], w0);
    barrier();
    wr(h->base + 8, kick);
    uint64_t end = now() + hz() * ms / 1000u;
    int rc = 0;
    while ((get(&q[2]) & ~15u) != tail) {
        if (get(&q[2]) & 1u) {                  /* halted: the TD that failed says why */
            rc = X_ERROR;
            for (unsigned i = 0; i < n; i++) if (get(&h->td[8 * i]) >> 28 == 4u) rc = X_STALL;
            break;
        }
        if (now() > end) { rc = X_ERROR; break; }
        udelay(5);
        if (rd(h->base + 0x0c) & 2u) wr(h->base + 0x0c, 2u);
    }
    put(&q[0], w0 | 1u << 14);
    barrier();
    if (rc) { mdelay(2); put(&q[2], tail); }
    return rc;
}
static uint32_t ohci_moved(volatile uint32_t *t, uint32_t at, uint32_t len) { uint32_t c = get(&t[1]); return c ? c - at : len; }
static int ohci_control(struct dev *d, const uint8_t setup[8], volatile uint8_t *buf, uint32_t len)
{
    struct hc *h = d->hc;
    volatile uint8_t *s = (volatile uint8_t *)&h->td[4 * 8];
    unsigned n = 0, in = setup[0] >> 7;
    for (int i = 0; i < 8; i++) s[i] = setup[i];
    ohci_td(h->td, 0, 2, bus(s), 8); n++;
    if (len) ohci_td(h->td + 8 * n++, in ? 2 : 1, 3, bus(buf), len);
    ohci_td(h->td + 8 * n++, len && in ? 1 : 2, 3, 0, 0);
    int rc = ohci_run(h, h->head, ohci_ed0(d, 0, d->mps0), n, 0, 2u, 1000);
    return rc ? rc : len ? (int)ohci_moved(h->td + 8, bus(buf), len) : 0;
}
static int ohci_bulk(struct pipe *p, volatile uint8_t *buf, uint32_t len)
{
    struct hc *h = p->dev->hc;
    uint32_t done = 0;
    do {                                        /* a TD may cross one page border only */
        uint32_t k = len - done > 4096u ? 4096u : len - done;
        ohci_td(h->td, p->addr >> 7 ? 2 : 1, 0, bus(buf) + done, k);
        int rc = ohci_run(h, h->work, ohci_ed0(p->dev, p->addr, p->mps), 1, p->toggle, 4u, 5000);
        p->toggle = get(&h->work[2]) >> 1 & 1u;
        if (rc) return rc;
        uint32_t m = ohci_moved(h->td, bus(buf) + done, k);
        done += m;
        if (m < k) break;
    } while (done < len);
    return (int)done;
}
static void ohci_queue(struct pipe *p)
{   /* two TDs in turn: the one the tail points to is not the controller's */
    volatile uint32_t *q = p->q, *t = p->q + 8 + 8 * p->toggle, *next = p->q + 8 + 8 * (p->toggle ^ 1u);
    ohci_td(t, 2, 0, bus(p->buf), p->mps);
    put(&t[2], bus(next));
    barrier();
    put(&q[1], bus(next));
    barrier();
    p->toggle ^= 1u;                            /* here: which TD, not the data toggle */
}
static int ohci_poll(struct pipe *p)
{
    volatile uint32_t *q = p->q, *t = p->q + 8 + 8 * (p->toggle ^ 1u);
    if (rd(p->dev->hc->base + 0x0c) & 2u) wr(p->dev->hc->base + 0x0c, 2u);
    if (get(&q[2]) & 1u) return X_ERROR;
    if ((get(&q[2]) & ~15u) != get(&q[1])) return X_NONE;
    return (int)ohci_moved(t, bus(p->buf), p->mps);
}
static int ohci_open(struct dev *d)
{
    static unsigned spread;
    for (unsigned i = 0; i < MAXPIPE; i++) {
        struct pipe *p = &d->pipe[i];
        if (!p->used || p->type != EP_INTR) continue;
        if (!p->q) p->q = dma_block();
        if (!p->q) return -1;
        p->group = spread++ & 7u;
        p->toggle = 0;
        volatile uint32_t *q = p->q;
        put(&q[1], bus(q + 8)); put(&q[2], bus(q + 8));
        put(&q[0], ohci_ed0(d, p->addr, p->mps));
        put(&q[3], get(&d->hc->chain[p->group][3]));
        barrier();
        put(&d->hc->chain[p->group][3], bus(q));
    }
    barrier();
    return 0;
}
static void ohci_unhalt(struct pipe *p)
{
    if (p->type == EP_INTR) put(&p->q[2], get(&p->q[1]));     /* halt and toggle 0, nothing queued */
    else p->toggle = 0;
}
static void ohci_close(struct dev *d)
{
    for (unsigned i = 0; i < MAXPIPE; i++) {
        struct pipe *p = &d->pipe[i];
        if (!p->used || !p->q) continue;
        put(&p->q[0], get(&p->q[0]) | 1u << 14);
        volatile uint32_t *at = d->hc->chain[p->group];
        for (unsigned n = 0; n < 64 && get(&at[3]); n++) {
            volatile uint32_t *next = from_bus(get(&at[3]));
            if (next == p->q) { put(&at[3], get(&p->q[3])); break; }
            at = next;
        }
    }
    barrier();
    mdelay(3);
    for (unsigned i = 0; i < MAXPIPE; i++) if (d->pipe[i].q) { dma_unblock(d->pipe[i].q); d->pipe[i].q = 0; }
}
static const struct hc_ops ohci_ops = { "OHCI", ohci_start, ohci_port, ohci_reset, set_address, no_step, no_step, ohci_open,
                                        ohci_control, ohci_bulk, ohci_queue, ohci_poll, ohci_unhalt, ohci_close };
