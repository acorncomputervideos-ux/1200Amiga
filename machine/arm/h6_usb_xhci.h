/* h6_usb_xhci.h - USB 3 host controller (xHCI 1.x), part of h6_usb.c.
 * After bm_xhci.c, which drives the Pi 4's and the Pi 500's.
 *
 * SPDX-License-Identifier: MIT
 */
#define TRB_TYPE(n) ((uint32_t)(n) << 10)
enum { T_NORMAL = 1, T_SETUP, T_DATA, T_STATUS, T_LINK = 6, T_ENABLE = 9, T_DISABLE, T_ADDRESS, T_CONFIG, T_EVAL,
       T_RESET_EP, T_STOP_EP, T_SET_DEQ, T_EV_TRANSFER = 32, T_EV_COMMAND };
#define RING_N 16u                              /* TRBs per ring, the last one the link; 256 bytes */
#define EVENTS 128u

static void ring_init(struct ring *r)
{
    for (unsigned i = 0; i < RING_N * 4; i++) put(&r->t[i], 0);
    put(&r->t[(RING_N - 1) * 4], bus(r->t));
    r->i = 0; r->cycle = 1;
}
static void ring_put(struct ring *r, uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
    volatile uint32_t *t = r->t + 4 * r->i;
    put(&t[0], a); put(&t[1], b); put(&t[2], c);
    barrier();
    put(&t[3], d | r->cycle);
    if (++r->i == RING_N - 1) {
        put(&r->t[4 * r->i + 3], TRB_TYPE(T_LINK) | 2u | (d & 1u << 4) | r->cycle);
        r->i = 0; r->cycle ^= 1u;
    }
    barrier();
}
static void xhci_events(struct hc *h)
{
    int any = 0;
    for (;;) {
        volatile uint32_t *e = h->evt.t + 4 * h->evt.i;
        uint32_t d3 = get(&e[3]);
        if ((d3 & 1u) != h->evt.cycle) break;
        barrier();
        uint32_t d2 = get(&e[2]), type = d3 >> 10 & 63u;
        if (type == T_EV_COMMAND) { h->cmd_code = d2 >> 24; h->cmd_slot = d3 >> 24; h->cmd_done = 1; }
        else if (type == T_EV_TRANSFER) {
            for (unsigned i = 0; i < MAXDEV; i++) {
                struct dev *d = &devs[i];
                if (!d->used || d->hc != h || d->slot != d3 >> 24) continue;
                for (unsigned k = 0; k <= MAXPIPE; k++) {
                    struct pipe *p = k ? &d->pipe[k - 1] : &d->ep0;
                    if (!p->used || p->dci != (d3 >> 16 & 31u)) continue;
                    /* control: the data stage reports only when it is short, the status stage always */
                    int last = get(&e[0]) == p->want;
                    if (p->type != EP_CTRL || !last) p->left = d2 & 0xffffffu;
                    if (p->type == EP_CTRL && !last && d2 >> 24 == 13u) continue;
                    p->code = (uint8_t)(d2 >> 24); p->done = 1;
                }
            }
        }
        if (++h->evt.i == EVENTS) { h->evt.i = 0; h->evt.cycle ^= 1u; }
        any = 1;
    }
    if (any) { wr(h->rt + 0x3c, 0); wr(h->rt + 0x38, bus(h->evt.t + 4 * h->evt.i) | 8u); }
}
static int xhci_command(struct hc *h, uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
    h->cmd_done = 0;
    ring_put(&h->cmd, a, b, c, d);
    wr(h->db, 0);
    uint64_t end = now() + hz();
    while (!h->cmd_done && now() < end) { xhci_events(h); udelay(5); }
    return h->cmd_done ? (int)h->cmd_code : -1;
}
static int xhci_start(struct hc *h)
{
    uint32_t cap = rd(h->base), s1 = rd(h->base + 4), s2 = rd(h->base + 8), cc = rd(h->base + 0x10);
    h->op = h->base + (cap & 0xffu);
    h->rt = h->base + (rd(h->base + 0x18) & ~31u);
    h->db = h->base + (rd(h->base + 0x14) & ~3u);
    h->nports = s1 >> 24; h->csz = cc & 4u ? 16 : 8;           /* words */
    if ((cap >> 16) < 0x95u || (cap >> 16) > 0x130u || !h->nports) return -1;
    if (h->nports > 15u) h->nports = 15u;
    wr(h->op, rd(h->op) & ~1u);
    if (wait_reg(h->op + 4, 1, 1, 100)) return -2;
    wr(h->op, 2u);
    if (wait_reg(h->op, 2u, 0, 1000) || wait_reg(h->op + 4, 1u << 11, 0, 1000)) return -3;
    uint32_t slots = s1 & 0xffu;
    wr(h->op + 0x38, slots > MAXDEV ? MAXDEV : slots);
    h->dcbaa = dma_alloc(256 * 8, 64);
    h->cmd.t = dma_alloc(RING_N * 16, 256);
    h->evt.t = dma_alloc(EVENTS * 16, 2048);
    volatile uint32_t *erst = dma_alloc(64, 64);
    uint32_t nsp = (s2 >> 27 & 31u) | (s2 >> 21 & 31u) << 5;
    volatile uint32_t *sp = nsp ? dma_alloc(nsp * 8, 64) : 0;
    if (!erst || (nsp && !sp)) return -4;
    for (uint32_t i = 0; i < nsp; i++) {
        volatile void *pg = dma_alloc(4096, 4096);
        if (!pg) return -4;
        put(&sp[2 * i], bus(pg));
    }
    if (nsp) put((volatile uint32_t *)h->dcbaa, bus(sp));
    ring_init(&h->cmd);
    h->evt.i = 0; h->evt.cycle = 1;
    put(&erst[0], bus(h->evt.t)); put(&erst[2], EVENTS);
    barrier();
    /* the DWC3 takes an address with its low half, others with the high one, written last: both */
    wr(h->op + 0x34, 0); wr(h->op + 0x30, bus(h->dcbaa)); wr(h->op + 0x34, 0);
    wr(h->op + 0x1c, 0); wr(h->op + 0x18, bus(h->cmd.t) | 1u); wr(h->op + 0x1c, 0);
    wr(h->rt + 0x28, 1);
    wr(h->rt + 0x3c, 0); wr(h->rt + 0x38, bus(h->evt.t)); wr(h->rt + 0x3c, 0);
    wr(h->rt + 0x34, 0); wr(h->rt + 0x30, bus(erst)); wr(h->rt + 0x34, 0);
    wr(h->rt + 0x20, 0);
    wr(h->op, 1u);
    if (wait_reg(h->op + 4, 1, 0, 100)) return -5;
    for (unsigned p = 1; p <= h->nports; p++) {
        uintptr_t a = h->op + 0x3f0 + 0x10 * p;
        if (!(rd(a) & 1u << 9)) wr(a, 1u << 9);
    }
    return 0;
}
/* what may be written back to a port register without a side effect */
#define PSC_KEEP(v) ((v) & 0x0e00c3e0u)
static int xhci_port(struct hc *h, unsigned p) { return rd(h->op + 0x3f0 + 0x10 * p) & 1u; }
static int xhci_reset(struct hc *h, unsigned p)
{
    uintptr_t a = h->op + 0x3f0 + 0x10 * p;
    uint32_t v = rd(a);
    if ((v >> 10 & 15u) != SP_SUPER || !(v & 2u)) {
        wr(a, PSC_KEEP(v) | 1u << 4);
        if (wait_reg(a, 1u << 21, 1u << 21, 500)) return -1;
        mdelay(20);
    }
    v = rd(a);
    wr(a, PSC_KEEP(v) | (v & 0xfe0000u));
    if (!(v & 1u) || !(v & 2u)) return -1;
    uint32_t s = v >> 10 & 15u;
    return s > SP_SUPER ? SP_SUPER : (int)s;
}

static volatile uint32_t *in_ctx(struct dev *d, unsigned i) { return d->in + d->hc->csz * i; }
static void in_clear(struct dev *d) { for (unsigned i = 0; i < 33u * d->hc->csz; i++) put(&d->in[i], 0); }
static void slot_ctx(struct dev *d, uint32_t last)
{
    volatile uint32_t *s = in_ctx(d, 1);
    put(&s[0], d->route | (uint32_t)d->speed << 20 | (d->nports ? 1u << 26 : 0) | last << 27);
    put(&s[1], (uint32_t)d->rootport << 16 | (uint32_t)d->nports << 24);
    put(&s[2], d->tt_slot | (uint32_t)d->tt_port << 8);
}
static void ep_ctx(struct dev *d, struct pipe *p, uint32_t type)
{
    volatile uint32_t *e = in_ctx(d, 1u + p->dci);
    uint32_t iv = 0;
    if (p->type == EP_INTR) {
        if (d->speed >= SP_HIGH) iv = p->interval ? p->interval - 1u : 0;
        else { uint32_t f = p->interval ? p->interval : 8; iv = 3; while (1u << (iv + 1) <= f * 8u && iv < 10u) iv++; }
        if (iv > 15u) iv = 15u;
    }
    put(&e[0], iv << 16);
    put(&e[1], 3u << 1 | type << 3 | (uint32_t)p->mps << 16);
    put(&e[2], (bus(p->r.t) + 16u * p->r.i) | p->r.cycle); put(&e[3], 0);
    put(&e[4], p->type == EP_INTR ? p->mps | (uint32_t)p->mps << 16 : p->type == EP_CTRL ? 8u : 1024u);
}
static int xhci_address(struct dev *d)
{
    struct hc *h = d->hc;
    if (!d->in) d->in = dma_alloc(33 * 64, 4096);              /* stay with this device's place in devs[] */
    if (!d->out) d->out = dma_alloc(32 * 64, 4096);
    if (!d->ep0.r.t) d->ep0.r.t = dma_alloc(RING_N * 16, 256);
    if (!d->in || !d->out || !d->ep0.r.t) return -1;
    if (xhci_command(h, 0, 0, 0, TRB_TYPE(T_ENABLE)) != 1) return -1;
    d->slot = (uint8_t)h->cmd_slot;
    for (unsigned i = 0; i < 32 * 16; i++) put(&d->out[i], 0);
    put((volatile uint32_t *)&h->dcbaa[d->slot], bus(d->out));
    put((volatile uint32_t *)&h->dcbaa[d->slot] + 1, 0);
    d->ep0.used = 1; d->ep0.dci = 1; d->ep0.type = EP_CTRL; d->ep0.mps = d->mps0; d->ep0.dev = d;
    ring_init(&d->ep0.r);
    in_clear(d);
    put(&d->in[1], 3u);
    slot_ctx(d, 1);
    ep_ctx(d, &d->ep0, 4);
    int rc = xhci_command(h, bus(d->in), 0, 0, TRB_TYPE(T_ADDRESS) | (uint32_t)d->slot << 24);
    return rc == 1 ? 0 : -rc - 10;
}
static int xhci_mps0(struct dev *d)
{
    d->ep0.mps = d->mps0;
    in_clear(d);
    put(&d->in[1], 2u);
    ep_ctx(d, &d->ep0, 4);
    return xhci_command(d->hc, bus(d->in), 0, 0, TRB_TYPE(T_EVAL) | (uint32_t)d->slot << 24) == 1 ? 0 : -1;
}
static int xhci_config(struct dev *d, uint32_t add, uint32_t last)
{
    put(&d->in[1], add | 1u);
    slot_ctx(d, last);
    int rc = xhci_command(d->hc, bus(d->in), 0, 0, TRB_TYPE(T_CONFIG) | (uint32_t)d->slot << 24);
    if (rc != 1) LOG("[USB] xHCI: Configure Endpoint %d\n", rc);
    return rc == 1 ? 0 : -1;
}
static int xhci_hub(struct dev *d) { in_clear(d); return xhci_config(d, 0, 1); }
static int xhci_open(struct dev *d)
{
    uint32_t add = 0, last = 1;
    in_clear(d);
    for (unsigned i = 0; i < MAXPIPE; i++) {
        struct pipe *p = &d->pipe[i];
        if (!p->used) continue;
        p->dci = (uint8_t)(2u * (p->addr & 15u) + (p->addr >> 7));
        if (!p->r.t) p->r.t = dma_block();
        if (!p->r.t) return -1;
        ring_init(&p->r);
        ep_ctx(d, p, p->type + (p->addr >> 7 ? 4u : 0u));
        add |= 1u << p->dci;
        if (p->dci > last) last = p->dci;
    }
    return add ? xhci_config(d, add, last) : 0;
}
/* a halted or stuck endpoint: empty its ring */
static void xhci_unhalt(struct pipe *p)
{
    struct dev *d = p->dev;
    uint32_t who = (uint32_t)d->slot << 24 | (uint32_t)p->dci << 16, state = get(&d->out[d->hc->csz * p->dci]) & 7u;
    if (state == 2u) xhci_command(d->hc, 0, 0, 0, TRB_TYPE(T_RESET_EP) | who);
    else if (state == 1u) xhci_command(d->hc, 0, 0, 0, TRB_TYPE(T_STOP_EP) | who);
    xhci_command(d->hc, (bus(p->r.t) + 16u * p->r.i) | p->r.cycle, 0, 0, TRB_TYPE(T_SET_DEQ) | who);
    p->done = 0;
}
static int xhci_wait(struct pipe *p, uint32_t ms)
{
    struct hc *h = p->dev->hc;
    wr(h->db + 4u * p->dev->slot, p->dci);
    uint64_t end = now() + hz() * ms / 1000u;
    while (!p->done) {
        xhci_events(h);
        if (now() > end) return X_ERROR;
        udelay(2);
    }
    return p->code == 1 || p->code == 13 ? 0 : p->code == 6 ? X_STALL : X_ERROR;
}
static int xhci_control(struct dev *d, const uint8_t s[8], volatile uint8_t *buf, uint32_t len)
{
    struct pipe *p = &d->ep0;
    uint32_t in = s[0] >> 7;
    p->done = 0;
    ring_put(&p->r, s[0] | s[1] << 8 | s[2] << 16 | (uint32_t)s[3] << 24, s[4] | s[5] << 8 | s[6] << 16 | (uint32_t)s[7] << 24,
             8, TRB_TYPE(T_SETUP) | 1u << 6 | (len ? in ? 3u : 2u : 0) << 16);
    if (len) ring_put(&p->r, bus(buf), 0, len, TRB_TYPE(T_DATA) | in << 16 | 1u << 2);
    p->left = 0;
    p->want = bus(p->r.t + 4 * p->r.i);
    ring_put(&p->r, 0, 0, 0, TRB_TYPE(T_STATUS) | (len && in ? 0 : 1u) << 16 | 1u << 5);
    int rc = xhci_wait(p, 1000);
    uint32_t left = p->left;
    if (rc) xhci_unhalt(p);
    return rc ? rc : (int)(len - (left > len ? len : left));
}
static int xhci_bulk(struct pipe *p, volatile uint8_t *buf, uint32_t len)
{   /* buf does not cross 64 KB: h6_usb.c aligns it */
    p->done = 0;
    ring_put(&p->r, bus(buf), 0, len, TRB_TYPE(T_NORMAL) | 1u << 5 | 1u << 2);
    int rc = xhci_wait(p, 5000);
    if (rc == X_ERROR) xhci_unhalt(p);
    return rc ? rc : (int)(len - (p->left > len ? len : p->left));
}
static void xhci_queue(struct pipe *p)
{
    p->done = 0;
    ring_put(&p->r, bus(p->buf), 0, p->mps, TRB_TYPE(T_NORMAL) | 1u << 5 | 1u << 2);
    wr(p->dev->hc->db + 4u * p->dev->slot, p->dci);
}
static int xhci_poll(struct pipe *p)
{
    xhci_events(p->dev->hc);
    if (!p->done) return X_NONE;
    if (p->code != 1 && p->code != 13) return X_ERROR;
    return (int)(p->mps - (p->left > p->mps ? p->mps : p->left));
}
static void xhci_close(struct dev *d)
{
    if (d->slot) xhci_command(d->hc, 0, 0, 0, TRB_TYPE(T_DISABLE) | (uint32_t)d->slot << 24);
    if (d->slot) put((volatile uint32_t *)&d->hc->dcbaa[d->slot], 0);
    for (unsigned i = 0; i < MAXPIPE; i++) if (d->pipe[i].r.t) { dma_unblock(d->pipe[i].r.t); d->pipe[i].r.t = 0; }
}
static const struct hc_ops xhci_ops = { "xHCI", xhci_start, xhci_port, xhci_reset, xhci_address, xhci_mps0, xhci_hub, xhci_open,
                                        xhci_control, xhci_bulk, xhci_queue, xhci_poll, xhci_unhalt, xhci_close };
