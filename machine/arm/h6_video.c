/* h6_video.c - the picture on the THEA1200 (docs/THEA1200.md).
 *
 * On a Pi the display chip (HVS) scales and mixes the Amiga's picture, the
 * scanlines, the menu and the mouse pointer by a list of planes. The H6 has no
 * HVS. aga_hvs.c still writes that list, in the Pi 500's words (pi500_hvs.h),
 * into plain memory; core 1 reads it here and draws the planes itself.
 *
 * The finished picture goes to the H6's display engine (DE3), which U-Boot has
 * left running, as its only layer. HDMI is not started from zero here.
 *
 * Register meanings: Linux drivers/gpu/drm/sun4i (sun8i_mixer.h,
 * sun8i_ui_layer.h, sun8i_ui_scaler.h, sun4i_tcon.h).
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */
#include <stdint.h>
#include <string.h>
#include "support.h"
#include "pi500.h"

#define HVS       (PI500_IO + 0x400000)
#define MAX_W     1920u
#define MAX_H     1080u

static uint32_t out_w = 1280, out_h = 720;
static unsigned back;                           /* the picture being drawn */
static int      have_display;

static inline uint32_t hvs(uintptr_t a) { return __builtin_bswap32(*(volatile uint32_t *)(HVS + a)); }
static uintptr_t picture(unsigned n) { return H6_VIDEO + (uintptr_t)n * ((out_w * out_h * 4u + 4095u) & ~4095u); }

/* ---- the output ------------------------------------------------------------ */

#ifdef H6_QEMU
/* QEMU's "ramfb": a frame buffer announced through the firmware interface.
   Device registers and structures there are big endian, like the kernel. */
static void fw_select(uint16_t key) { *(volatile uint16_t *)H6_PHYS(H6_FWCFG + 8) = key; __asm__ volatile("dsb sy"); }
static uint8_t fw_byte(void) { return *(volatile uint8_t *)H6_PHYS(H6_FWCFG); }
static uint32_t fw_u32(void) { uint32_t v = 0; for (int i = 0; i < 4; i++) v = v << 8 | fw_byte(); return v; }

static int output_init(void)
{
    static struct { uint32_t control, length; uint64_t address; } dma __attribute__((aligned(64)));
    static struct { uint64_t addr; uint32_t fourcc, flags, w, h, stride, pad; } cfg __attribute__((aligned(64)));
    extern uintptr_t mmu_virt2phys(uintptr_t addr);
    uint16_t key = 0;
    fw_select(0x19);
    for (uint32_t n = fw_u32(); n && !key; n--) {
        char name[56];
        (void)fw_u32();
        uint16_t k = (uint16_t)(fw_u32() >> 16);
        for (int i = 0; i < 56; i++) name[i] = (char)fw_byte();
        if (!strcmp(name, "etc/ramfb")) key = k;
    }
    if (!key) return 0;
    cfg.addr = picture(0); cfg.fourcc = 0x34325258;     /* XRGB8888: bytes B, G, R, x */
    cfg.w = out_w; cfg.h = out_h; cfg.stride = out_w * 4;
    dma.control = (uint32_t)key << 16 | 0x18;           /* select, write */
    dma.length = 28;
    dma.address = mmu_virt2phys((uintptr_t)&cfg);
    arm_flush_cache((uintptr_t)&cfg, sizeof cfg);
    arm_flush_cache((uintptr_t)&dma, sizeof dma);
    *(volatile uint64_t *)H6_PHYS(H6_FWCFG + 16) = mmu_virt2phys((uintptr_t)&dma);
    __asm__ volatile("dsb sy");
    kprintf("[H6] QEMU ramfb %ux%u\n", out_w, out_h);
    return 1;
}
static void output_show(unsigned n) { (void)n; }        /* one picture only: changed in place */
#define PICTURES 1u
#else
#define PICTURES 3u
#define BLD(x)    (H6_MIXER0 + 0x0800 + (x))
#define CH(n, x)  (H6_MIXER0 + 0x1000 + (n) * 0x800u + (x))
#define UI        1u                                    /* channel 0 is the video channel */

/* Is a picture on its way to the TV already? The clocks first: the units
   themselves only answer when theirs run. */
static int output_running(void)
{
    uint32_t de = h6_rd(H6_CCU + 0x60c), tv = h6_rd(H6_CCU + 0xb9c), hd = h6_rd(H6_CCU + 0xb1c);
    uint32_t dclk = h6_rd(H6_CCU + 0x600), tclk = h6_rd(H6_CCU + 0xb80);
    kprintf("[H6] clocks: DE %08x/%08x TCON-TV %08x/%08x HDMI %08x\n", dclk, de, tclk, tv, hd);
    if ((de & 0x10001) != 0x10001 || (tv & 0x10001) != 0x10001 || !(dclk >> 31) || !(tclk >> 31)) return 0;
    uint32_t gate = h6_rd(H6_DE_CLK), bus = h6_rd(H6_DE_CLK + 4), reset = h6_rd(H6_DE_CLK + 8);
    uint32_t ctl = h6_rd(H6_TCON_TV + 0x90), size = h6_rd(H6_TCON_TV + 0x94);
    kprintf("[H6] DE gates %08x %08x %08x, TCON-TV control %08x, size %08x\n", gate, bus, reset, ctl, size);
    if (!(gate & bus & reset & 1) || !(ctl >> 31)) return 0;
    kprintf("[H6] TCON-TV timing %08x %08x %08x\n", h6_rd(H6_TCON_TV + 0xa0), h6_rd(H6_TCON_TV + 0xa4), h6_rd(H6_TCON_TV + 0xa8));
    kprintf("[H6] mixer: control %08x size %08x pipes %08x route %08x out %08x\n", h6_rd(H6_MIXER0), h6_rd(H6_MIXER0 + 0xc),
            h6_rd(BLD(0)), h6_rd(BLD(0x80)), h6_rd(BLD(0x8c)));
    out_w = (size >> 16 & 0xfff) + 1;
    out_h = (size & 0xfff) + 1;
    if (ctl & 1u << 20) out_h *= 2;                     /* interlaced */
    return (h6_rd(H6_MIXER0) & 1) && out_w >= 640 && out_h >= 400 && out_w <= MAX_W && out_h <= MAX_H;
}
static void output_show(unsigned n)
{
    h6_wr(CH(UI, 0x10), (uint32_t)picture(n));
    h6_wr(H6_MIXER0 + 8, 1);                            /* taken over at the next picture start */
}
static int output_init(void)
{
    if (!output_running()) {
        out_w = 1280; out_h = 720;
        kprintf("[H6] U-Boot left no running HDMI picture: the Amiga runs without a display.\n"
                "[H6] Please send this log (docs/THEA1200.md, \"What to report\").\n");
        return 0;
    }
    const uint32_t size = (out_h - 1) << 16 | (out_w - 1);
    for (unsigned c = 0; c < 4; c++) {                  /* the other channels off */
        if (c == UI) continue;
        for (unsigned l = 0; l < 4; l++) {
            uintptr_t attr = CH(c, l * (c ? 0x20 : 0x30));
            h6_wr(attr, h6_rd(attr) & ~1u);
        }
    }
    for (unsigned l = 1; l < 4; l++) h6_wr(CH(UI, l * 0x20), 0);
    h6_wr(H6_MIXER0 + 0x28000, 0);                      /* channel 1's scaler */
    h6_wr(CH(UI, 0x00), 0xff000000u | 7u << 8 | 1u << 1 | 1u);  /* BGRX8888: bytes x, R, G, B; opaque; on */
    h6_wr(CH(UI, 0x04), size);
    h6_wr(CH(UI, 0x08), 0);
    h6_wr(CH(UI, 0x0c), out_w * 4);
    h6_wr(CH(UI, 0x80), 0);
    h6_wr(CH(UI, 0x88), size);
    h6_wr(BLD(0x04), 0xff000000u);                      /* pipe 0: this channel, whole picture */
    h6_wr(BLD(0x08), size);
    h6_wr(BLD(0x0c), 0);
    h6_wr(BLD(0x80), UI);
    h6_wr(BLD(0x00), 1u << 8 | 1u);
    output_show(0);
    kprintf("[H6] took over U-Boot's display, %ux%u\n", out_w, out_h);
    return 1;
}
#endif

void h6_video_init(void)
{
    have_display = output_init();
    for (unsigned n = 0; n < PICTURES; n++) {
        memset((void *)H6_PHYS(picture(n)), 0, out_w * out_h * 4);
        arm_flush_cache(H6_PHYS(picture(n)), out_w * out_h * 4);
    }
    memset((void *)H6_PHYS(H6_LOGO), 0, out_w * out_h * 2);
    arm_flush_cache(H6_PHYS(H6_LOGO), out_w * out_h * 2);
    pi500_screen = (struct pi500_screen){ H6_LOGO, out_w, out_h, out_w * 2, 2, 0 };
}

/* ---- the planes ------------------------------------------------------------- */

struct plane {
    uint32_t  format, order, opaque;
    uint32_t  x, y, w, h, src_w, src_h, pitch, step_x, step_y;
    uintptr_t phys;
};
#define MAX_PLANES 6u

/* the reverse of p5_words() in pi500_hvs.h. -1: no list, or one being written */
static int read_list(struct plane *p)
{
    uint32_t o = hvs(0x110) & 0xfff;
    for (unsigned n = 0; n < MAX_PLANES; n++, p++) {
        uint32_t d[20], c = hvs(0x4000 + 4 * o), words = c >> 24 & 63;
        if (c == 0x80000000u) return (int)n;
        if (!(c >> 30 & 1) || words < 8 || words > 20 || o + words >= 4096) return -1;
        for (unsigned i = 0; i < words; i++) d[i] = hvs(0x4000 + 4 * (o + i));
        o += words;
        unsigned k = c & 1u << 15 ? 3 : 4;              /* the source size */
        p->format = c & 0x1f; p->order = c >> 13 & 3; p->opaque = (c >> 18 & 3) == 3;
        p->x = d[1] & 0x1fff; p->y = d[1] >> 16 & 0x1fff;
        p->src_w = (d[k] & 0x1fff) + 1; p->src_h = (d[k] >> 16 & 0x1fff) + 1;
        p->w = k == 4 ? (d[3] & 0x1fff) + 1 : p->src_w;
        p->h = k == 4 ? (d[3] >> 16 & 0x1fff) + 1 : p->src_h;
        p->phys = (uintptr_t)(d[k + 2] & 0xff) << 32 | d[k + 3];
        p->pitch = d[k + 4] & 0x1ffff;
        if (p->x >= out_w || p->y >= out_h || p->src_w > MAX_W) return -1;
        /* RAM only, whatever the list says */
        if (p->phys < 0x40000000u || p->phys + (uint64_t)p->pitch * p->src_h + p->src_w * 4u > 0x60000000u) return -1;
        p->step_x = (uint32_t)(((uint64_t)p->src_w << 16) / p->w);
        p->step_y = (uint32_t)(((uint64_t)p->src_h << 16) / p->h);
        if (p->x + p->w > out_w) p->w = out_w - p->x;
        if (p->y + p->h > out_h) p->h = out_h - p->y;
    }
    return (int)MAX_PLANES;
}

/* one line of a plane as 0xAARRGGBB, each source pixel once */
static void fetch(const struct plane *p, uint32_t row, uint32_t *to)
{
    uintptr_t from = H6_PHYS(p->phys + (uint64_t)p->pitch * row);
    uint32_t n = p->src_w;
    /* the other cores write past the caches: what this one still holds is old */
    arm_dcache_invalidate(from, n * (p->format == 7 ? 4 : 2));
    if (p->format == 7) {
        const uint32_t *s = (const uint32_t *)from;
        switch (p->order) {                             /* bytes in memory */
        case 1: memcpy(to, s, n * 4); break;                                                        /* A R G B */
        case 2: for (uint32_t i = 0; i < n; i++) to[i] = __builtin_bswap32(s[i]); break;            /* B G R A */
        case 3: for (uint32_t i = 0; i < n; i++) to[i] = s[i] >> 8 | s[i] << 24; break;             /* R G B A */
        default: for (uint32_t i = 0; i < n; i++) { uint32_t v = __builtin_bswap32(s[i]);           /* A B G R */
                     to[i] = v >> 8 | v << 24; }
        }
    } else {
        const uint16_t *s = (const uint16_t *)from;     /* little endian: 4 = R5G6B5, 2 = R5G5B5 */
        for (uint32_t i = 0; i < n; i++) {
            uint32_t v = __builtin_bswap16(s[i]), r, g, b;
            if (p->format == 4) { r = v >> 11 & 31; g = v >> 5 & 63; g = g << 2 | g >> 4; }
            else                { r = v >> 10 & 31; g = v >> 5 & 31; g = g << 3 | g >> 2; }
            b = v & 31;
            to[i] = 0xff000000u | (r << 3 | r >> 2) << 16 | g << 8 | (b << 3 | b >> 2);
        }
    }
}

static inline uint32_t blend(uint32_t under, uint32_t over)
{
    uint32_t a = over >> 24;
    if (a == 255) return over;
    if (!a) return under;
    a += a >> 7;                                        /* 0-256 */
    uint32_t rb = ((over & 0xff00ff) * a + (under & 0xff00ff) * (256 - a)) >> 8 & 0xff00ff;
    uint32_t g  = ((over & 0x00ff00) * a + (under & 0x00ff00) * (256 - a)) >> 8 & 0x00ff00;
    return 0xff000000u | rb | g;
}

static void stretch(const struct plane *p, const uint32_t *src, uint32_t *line, int opaque)
{
    uint32_t *to = line + p->x, w = p->w, step = p->step_x;
    if (opaque) {
        if (step == 0x10000) memcpy(to, src, w * 4);
        else if (step == 0x8000) { for (uint32_t i = 0; i < w; i++) to[i] = src[i >> 1]; }
        else for (uint32_t i = 0, at = 0; i < w; i++, at += step) to[i] = src[at >> 16];
    } else for (uint32_t i = 0, at = 0; i < w; i++, at += step) to[i] = blend(to[i], src[at >> 16]);
}

int h6_video_frame(void)
{
    static struct plane p[MAX_PLANES];
    static uint32_t src[MAX_PLANES][MAX_W], base[MAX_W], line[MAX_W];
    uint32_t have[MAX_PLANES], base_row = ~0u;
    if (!have_display) return 0;
    int n = read_list(p);
    static int seen;                                    /* before the first list: the start picture */
    if (n >= 0) seen = 1;
    else {
        if (seen) return 0;
        n = 1;
        p[0] = (struct plane){ 4, 0, 1, 0, 0, out_w, out_h, out_w, out_h, out_w * 2, 0x10000, 0x10000, H6_LOGO };
    }
    for (int i = 0; i < n; i++) have[i] = ~0u;
    uint32_t *to = (uint32_t *)H6_PHYS(picture(back));
    memset(base, 0, sizeof base);
    for (uint32_t y = 0; y < out_h; y++, to += out_w) {
        const uint32_t *done = line;
        int first = 0;
        /* The Amiga's picture: several lines of the display show the same one */
        if (n && p[0].opaque) {
            uint32_t r = y >= p[0].y && y < p[0].y + p[0].h ? (y - p[0].y) * p[0].step_y >> 16 : ~1u;
            if (r != base_row) {
                memset(base, 0, out_w * 4);
                if (r != ~1u) { fetch(&p[0], r, src[0]); stretch(&p[0], src[0], base, 1); }
                base_row = r;
            }
            first = 1;
        }
        int copied = 0;
        for (int i = first; i < n; i++) {
            if (y < p[i].y || y >= p[i].y + p[i].h) continue;
            uint32_t r = (y - p[i].y) * p[i].step_y >> 16;
            if (!copied) { memcpy(line, base, out_w * 4); copied = 1; }
            if (r != have[i]) { fetch(&p[i], r, src[i]); have[i] = r; }
            stretch(&p[i], src[i], line, (int)p[i].opaque);
        }
        if (!copied) done = base;
#ifdef H6_QEMU                                          /* ramfb does not know the H6's byte order */
        for (uint32_t i = 0; i < out_w; i++) to[i] = __builtin_bswap32(done[i]);
#else
        memcpy(to, done, out_w * 4);
#endif
        arm_flush_cache((uintptr_t)to, out_w * 4);
    }
    output_show(back);
    back = (back + 1) % PICTURES;
    return 1;
}
