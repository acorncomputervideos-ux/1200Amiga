/* h6_usb_ehci.h - USB 2 host controller (EHCI 1.0), part of h6_usb.c.
 *
 * One control or bulk transfer at a time, waited for. Interrupt endpoints are
 * asked every 8 ms, spread over eight groups of frames. Slow devices behind a
 * fast hub use split transactions; slow ones straight on a socket belong to
 * the companion (h6_usb_ohci.h).
 *
 * SPDX-License-Identifier: MIT
 */
#define EH_T        1u                          /* link: ends here */
#define EH_QH       2u
#define TD_ACTIVE   0x80u
#define TD_HALTED   0x40u
#define TD_PID(p)   ((uint32_t)(p) << 8)        /* 0 OUT, 1 IN, 2 SETUP */
#define PORTSC(p)   (0x44u + 4u * ((p) - 1u))
#define PORT_W1C    0x2au

static int ehci_start(struct hc *h)
{
    uint32_t cap = rd(h->base), hcs = rd(h->base + 4), hcc = rd(h->base + 8);
    h->op = h->base + (cap & 0xffu);
    h->nports = hcs & 15u;
    if ((cap >> 16) < 0x95u || (cap >> 16) > 0x120u || !h->nports) return -1;
    /* take it from a BIOS, where there is one */
    uint32_t e = hcc >> 8 & 0xffu;
    (void)e;                                    /* PCI only; QEMU has none */
    wr(h->op, rd(h->op) & ~0x31u);
    if (wait_reg(h->op + 4, 1u << 12, 1u << 12, 50)) return -2;
    wr(h->op, 2u);
    if (wait_reg(h->op, 2u, 0, 250)) return -3;
    h->frames = dma_alloc(4096, 4096);
    h->head   = dma_alloc(128, 128);
    h->work   = dma_alloc(128, 128);
    h->td     = dma_alloc(6 * 64, 64);
    h->stop   = dma_alloc(64, 64);
    if (!h->stop) return -4;
    put(&h->stop[0], EH_T); put(&h->stop[1], EH_T);
    /* the ring of control and bulk: a head that never does anything */
    put(&h->head[0], bus(h->head) | EH_QH);
    put(&h->head[1], 1u << 15 | 2u << 12 | 64u << 16);
    put(&h->head[2], 1u << 30);
    put(&h->head[4], EH_T); put(&h->head[5], EH_T); put(&h->head[6], TD_HALTED);
    for (unsigned g = 0; g < 8; g++) {          /* one idle queue head per group */
        volatile uint32_t *q = h->chain[g] = dma_alloc(128, 128);
        if (!q) return -4;
        put(&q[0], EH_T); put(&q[1], 2u << 12 | 64u << 16); put(&q[2], 1u << 30 | 1u);
        put(&q[4], EH_T); put(&q[5], EH_T); put(&q[6], TD_HALTED);
    }
    for (unsigned f = 0; f < 1024; f++) put(&h->frames[f], bus(h->chain[f & 7]) | EH_QH);
    wr(h->op + 0x08, 0);
    wr(h->op + 0x10, 0);
    wr(h->op + 0x14, bus(h->frames));
    wr(h->op + 0x18, bus(h->head));
    wr(h->op, 1u << 16 | 0x31u);                /* run, both lists */
    if (wait_reg(h->op + 4, 1u << 12, 0, 50)) return -5;
    wr(h->op + 0x40, 1);                        /* the ports to this controller */
    for (unsigned p = 1; p <= h->nports; p++) wr(h->op + PORTSC(p), (rd(h->op + PORTSC(p)) & ~PORT_W1C) | 1u << 12);
    return 0;
}
static int ehci_port(struct hc *h, unsigned p)
{
    uint32_t v = rd(h->op + PORTSC(p));
    return (v & 1u) && !(v & 1u << 13);
}
static int ehci_reset(struct hc *h, unsigned p)
{
    uintptr_t a = h->op + PORTSC(p);
    uint32_t v = rd(a) & ~PORT_W1C;
    if ((v >> 10 & 3u) != 1u) {                 /* a low speed device says so before the reset */
        wr(a, (v & ~4u) | 1u << 8);
        mdelay(50);
        wr(a, rd(a) & ~(PORT_W1C | 1u << 8));
        wait_reg(a, 1u << 8, 0, 5);
        mdelay(3);
        v = rd(a);
        wr(a, v);                               /* clears the change bits */
        if (!(v & 1u)) return -1;
        if (v & 4u) return SP_HIGH;
        v &= ~PORT_W1C;
    }
    wr(a, v | 1u << 13);                        /* the companion's */
    return 0;
}

static void ehci_qh(struct dev *d, volatile uint32_t *q, uint32_t ep, uint32_t mps, int control)
{
    uint32_t eps = d->speed == SP_HIGH ? 2u : d->speed == SP_LOW ? 1u : 0u;
    put(&q[1], d->addr | (ep & 15u) << 8 | eps << 12 | (control ? 1u << 14 : 0) | mps << 16 |
               (control && eps != 2u ? 1u << 27 : 0) | (eps == 2u && !control ? 4u << 28 : 0));
    put(&q[2], 1u << 30 | (eps != 2u ? (uint32_t)d->tt_addr << 16 | (uint32_t)d->tt_port << 23 : 0));
}
/* data of up to 16 KB */
static void ehci_td(volatile uint32_t *t, uint32_t next, uint32_t alt, uint32_t pid, uint32_t toggle, uint32_t at, uint32_t len)
{
    put(&t[0], next); put(&t[1], alt);
    put(&t[3], at);
    for (uint32_t i = 1; i < 5; i++) put(&t[3 + i], (at & ~4095u) + i * 4096u);
    for (uint32_t i = 8; i < 13; i++) put(&t[i], 0);
    put(&t[2], TD_ACTIVE | TD_PID(pid) | 3u << 10 | len << 16 | toggle << 31);
}
/* n TDs, data from TD "first" on; the bytes moved */
static int ehci_run(struct hc *h, unsigned n, uint32_t toggle, uint32_t ms)
{
    volatile uint32_t *q = h->work;
    for (unsigned i = 7; i < 17; i++) put(&q[i], 0);
    put(&q[3], 0); put(&q[4], bus(h->td)); put(&q[5], EH_T); put(&q[6], toggle << 31);
    put(&q[0], bus(h->head) | EH_QH);
    barrier();
    put(&h->head[0], bus(q) | EH_QH);
    int rc = X_ERROR;
    uint64_t end = now() + hz() * ms / 1000u;
    for (unsigned i = 0;;) {
        uint32_t t = get(&h->td[i * 16 + 2]);
        if (!(t & TD_ACTIVE)) {
            if (t & TD_HALTED) { rc = t & 0x38u ? X_ERROR : X_STALL; break; }
            if (++i == n) { rc = 0; break; }
            if (t >> 16 & 0x7fffu && (get(&h->td[(i - 1) * 16 + 1]) & ~31u) == bus(h->stop)) { rc = 0; break; }  /* short: the rest is skipped */
            continue;
        }
        if (get(&q[6]) & TD_HALTED) { uint32_t s = get(&q[6]); rc = s & 0x38u ? X_ERROR : X_STALL; break; }
        if (now() > end) break;
        udelay(2);
    }
    /* out of the ring, and wait until the controller has seen it */
    put(&h->head[0], bus(h->head) | EH_QH);
    barrier();
    wr(h->op + 4, 1u << 5);
    wr(h->op, rd(h->op) | 1u << 6);
    wait_reg(h->op + 4, 1u << 5, 1u << 5, 20);
    wr(h->op + 4, 1u << 5);
    return rc;
}
static int ehci_control(struct dev *d, const uint8_t setup[8], volatile uint8_t *buf, uint32_t len)
{
    struct hc *h = d->hc;
    volatile uint8_t *s = (volatile uint8_t *)&h->td[5 * 16];
    volatile uint32_t *t = h->td;
    unsigned n = 0, in = setup[0] >> 7;
    for (int i = 0; i < 8; i++) s[i] = setup[i];
    ehci_qh(d, h->work, 0, d->mps0, 1);
    ehci_td(t, bus(t + 16), EH_T, 2, 0, bus(s), 8); n++;
    if (len) { ehci_td(t + 16, bus(t + 32), EH_T, in, 1, bus(buf), len); n++; }
    ehci_td(t + 16 * n, EH_T, EH_T, len && in ? 0 : 1, 1, 0, 0); n++;
    int rc = ehci_run(h, n, 0, 1000);
    return rc ? rc : len ? (int)(len - (get(&t[16 + 2]) >> 16 & 0x7fffu)) : 0;
}
static int ehci_bulk(struct pipe *p, volatile uint8_t *buf, uint32_t len)
{
    struct hc *h = p->dev->hc;
    uint32_t in = p->addr >> 7, n = 0, left = len, done = 0;
    if (len > 65536u) return X_ERROR;
    do {
        uint32_t k = left > 16384u ? 16384u : left;
        volatile uint32_t *t = h->td + 16 * n;
        left -= k; n++;
        ehci_td(t, left ? bus(t + 16) : EH_T, bus(h->stop), in, 0, bus(buf) + 16384u * (n - 1), k);
    } while (left);
    ehci_qh(p->dev, h->work, p->addr, p->mps, 0);
    int rc = ehci_run(h, n, p->toggle, 5000);
    p->toggle = (uint8_t)(get(&h->work[6]) >> 31);
    if (rc) return rc;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t k = len - 16384u * i > 16384u ? 16384u : len - 16384u * i, r = get(&h->td[16 * i + 2]) >> 16 & 0x7fffu;
        done += k - r;
        if (r) break;
    }
    return (int)done;
}

static void ehci_queue(struct pipe *p)
{
    volatile uint32_t *t = p->q + 32;
    ehci_td(t, EH_T, EH_T, 1, 0, bus(p->buf), p->mps);
    barrier();
    put(&p->q[5], EH_T);
    put(&p->q[4], bus(t));
    barrier();
}
static int ehci_poll(struct pipe *p)
{
    uint32_t t = get(&p->q[32 + 2]);
    if (t & TD_ACTIVE) return X_NONE;
    if (t & TD_HALTED) return X_ERROR;
    return (int)(p->mps - (t >> 16 & 0x7fffu));
}
static int ehci_open(struct dev *d)
{
    static unsigned spread;
    for (unsigned i = 0; i < MAXPIPE; i++) {
        struct pipe *p = &d->pipe[i];
        if (!p->used || p->type != EP_INTR) continue;
        if (!p->q) p->q = dma_block();          /* 128 bytes queue head, then the TD */
        if (!p->q) return -1;
        p->group = spread++ & 7u;
        volatile uint32_t *q = p->q;
        ehci_qh(d, q, p->addr, p->mps, 0);
        uint32_t sm = d->speed == SP_HIGH ? 1u << p->group : p->group & 1u ? 0x02u | 0x3800u : 0x01u | 0x1c00u;
        put(&q[1], get(&q[1]) & 0x0fffffffu);
        put(&q[2], get(&q[2]) | sm);
        put(&q[3], 0); put(&q[4], EH_T); put(&q[5], EH_T); put(&q[6], 0);
        put(&q[0], get(&d->hc->chain[p->group][0]));
        barrier();
        put(&d->hc->chain[p->group][0], bus(q) | EH_QH);
    }
    barrier();
    return 0;
}
static void ehci_unhalt(struct pipe *p)
{
    p->toggle = 0;
    if (p->type == EP_INTR) { put(&p->q[4], EH_T); barrier(); put(&p->q[6], 0); }
}
static void ehci_close(struct dev *d)
{
    for (unsigned i = 0; i < MAXPIPE; i++) {
        struct pipe *p = &d->pipe[i];
        if (!p->used || !p->q) continue;
        volatile uint32_t *at = d->hc->chain[p->group];
        for (unsigned n = 0; n < 64 && !(get(&at[0]) & EH_T); n++) {
            volatile uint32_t *next = from_bus(get(&at[0]) & ~31u);
            if (next == p->q) { put(&at[0], get(&p->q[0])); break; }
            at = next;
        }
    }
    barrier();
    mdelay(3);                                  /* the controller may still be reading them */
    for (unsigned i = 0; i < MAXPIPE; i++) if (d->pipe[i].q) { dma_unblock(d->pipe[i].q); d->pipe[i].q = 0; }
}
static int no_step(struct dev *d) { (void)d; return 0; }
static int set_address(struct dev *d)           /* EHCI, OHCI: a request; xHCI has a command */
{
    uint8_t a = d->addr;
    d->addr = 0;
    int rc = control(d, 0x00, 5, a, 0, 0, 0);
    d->addr = a;
    return rc;
}
static const struct hc_ops ehci_ops = { "EHCI", ehci_start, ehci_port, ehci_reset, set_address, no_step, no_step, ehci_open,
                                        ehci_control, ehci_bulk, ehci_queue, ehci_poll, ehci_unhalt, ehci_close };
