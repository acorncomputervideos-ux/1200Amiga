/*
 * display.c - Lisa (AGA Denise): bitplanes to pixels, one line at a time.
 *
 * Output is a 32-bit 0x00RRGGBB framebuffer of DISPLAY_W x DISPLAY_H in
 * hires pixels, one row per PAL line (no interlace yet), starting at beam
 * line DISPLAY_Y0 and lores position DISPLAY_X0.
 *
 * Supported: 1-8 planes, lores/hires (superhires drawn as hires), EHB,
 * HAM6/HAM8, dual playfield, playfield scroll, BPLCON4 XOR, the AGA
 * 24-bit palette with banks, and FMODE fetch widths.
 * Sprites are drawn over the result by sprite.c.
 * Not yet: collisions, genlock, mid-line changes.
 */
#include "amiga.h"
#include "custom.h"

#include <string.h>

static inline uint32_t rgb12_to_24(uint16_t v, uint32_t old, int loct)
{
    uint32_t r = (v >> 8) & 0xF, g = (v >> 4) & 0xF, b = v & 0xF;
    if (loct)   /* AGA: write the low nibbles only */
        return (old & 0xF0F0F0) | r << 16 | g << 8 | b;
    return (r * 0x11) << 16 | (g * 0x11) << 8 | (b * 0x11);
}

void display_write_color(custom_t *c, unsigned reg, uint16_t v)
{
    uint16_t con3 = c->regs[R_BPLCON3 >> 1];
    unsigned idx = ((con3 >> 13) & 7) * 32 + ((reg - 0x180) >> 1);
    c->palette[idx] = rgb12_to_24(v, c->palette[idx], (con3 >> 9) & 1);
}

void display_update_diw(custom_t *c)
{
    uint16_t strt = c->regs[R_DIWSTRT >> 1], stop = c->regs[R_DIWSTOP >> 1];
    c->diw_vstart = strt >> 8;
    c->diw_hstart = strt & 0xFF;
    c->diw_vstop  = (uint16_t)((stop >> 8) | ((stop & 0x8000) ? 0 : 0x100));
    c->diw_hstop  = (uint16_t)((stop & 0xFF) | 0x100);
    if (c->diwhigh_valid) {
        uint16_t hi = c->regs[R_DIWHIGH >> 1];
        c->diw_vstart = (uint16_t)((c->diw_vstart & 0xFF) | (hi & 7) << 8);
        c->diw_vstop  = (uint16_t)((c->diw_vstop & 0xFF) | ((hi >> 8) & 7) << 8);
        c->diw_hstart = (uint16_t)((c->diw_hstart & 0xFF) | ((hi >> 5) & 1) << 8);
        c->diw_hstop  = (uint16_t)((c->diw_hstop & 0xFF) | ((hi >> 13) & 1) << 8);
    }
}

static uint16_t rd(amiga_t *a, uint32_t p)
{
    p &= CHIP_RAM_SIZE - 2;
    return (uint16_t)(a->chip_ram[p] << 8 | a->chip_ram[p + 1]);
}

#define MAX_WORDS 64                  /* per plane per line                  */

/* Fetch this line's bitplanes and, if row is set, draw them into it,
 * marking opaque pixels in pfm. */
static void bitplanes(amiga_t *a, uint32_t *row, uint8_t *pfm, int planes, int hmin, int hmax)
{
    custom_t *c = &a->custom;
    uint16_t con0 = c->regs[R_BPLCON0 >> 1];
    int hires = (con0 & 0x8000) || (con0 & 0x40);
    uint32_t border = c->palette[0];

    /* How many words each plane fetches this line. */
    unsigned fmode = c->regs[R_FMODE >> 1] & 3;
    unsigned mult = fmode == 0 ? 1 : fmode == 3 ? 4 : 2;
    unsigned ddfstrt = c->regs[R_DDFSTRT >> 1] & 0xFC, ddfstop = c->regs[R_DDFSTOP >> 1] & 0xFC;
    if (ddfstop < ddfstrt) return;
    unsigned words = ((ddfstop - ddfstrt) / (8 * mult) + 1) * mult * (hires ? 2 : 1);
    if (words > MAX_WORDS) words = MAX_WORDS;

    static uint16_t data[8][MAX_WORDS];
    for (int p = 0; p < planes; p++) {
        for (unsigned w = 0; w < words; w++) data[p][w] = rd(a, c->bplpt[p] + w * 2);
        c->bplpt[p] += words * 2;
        c->bplpt[p] += (uint32_t)(int32_t)(int16_t)c->regs[((p & 1) ? R_BPL2MOD : R_BPL1MOD) >> 1];
    }
    if (!row) return;

    /* Pixel layout: lores pixels are 2 output pixels wide, hires 1. */
    int px_w = hires ? 1 : 2;
    int first = (int)ddfstrt * 2 + (hires ? 9 : 17);    /* lores position of pixel 0 */
    uint16_t con1 = c->regs[R_BPLCON1 >> 1];
    int scroll_odd = (con1 & 0xF) * 2 / px_w, scroll_even = ((con1 >> 4) & 0xF) * 2 / px_w;
    int ham = (con0 & 0x0800) != 0, dpf = (con0 & 0x0400) != 0;
    int ehb = planes == 6 && !ham && !dpf && !(c->regs[R_BPLCON2 >> 1] & 0x0200);
    uint8_t xor_mask = (uint8_t)(c->regs[R_BPLCON4 >> 1] >> 8);
    unsigned pf2of = (c->regs[R_BPLCON3 >> 1] >> 10) & 7;      /* 3 (=8) at reset */
    unsigned pf2_offset = pf2of ? 1u << pf2of : 0;

    int npix = (int)words * 16;
    int x0 = (first - DISPLAY_X0) * 2;                  /* in output pixels */
    uint32_t ham_color = border;

    for (int i = 0; i < npix; i++) {
        unsigned idx = 0;
        for (int p = 0; p < planes; p++) {
            int s = i - ((p & 1) ? scroll_even : scroll_odd);
            if (s < 0) continue;
            idx |= (unsigned)((data[p][s >> 4] >> (15 - (s & 15))) & 1) << p;
        }
        uint32_t color;
        uint8_t opaque = idx ? 2 : 0;                   /* single playfield: PF2P */
        if (ham) {
            unsigned ctl, val;
            if (planes == 8) { ctl = idx >> 6; val = idx & 0x3F; }
            else             { ctl = (idx >> 4) & 3; val = idx & 0xF; }
            if (planes == 8) {
                switch (ctl) {
                case 0:  ham_color = c->palette[val ^ xor_mask]; break;
                case 1:  ham_color = (ham_color & 0xFFFF03) | val << 2; break;   /* blue  */
                case 2:  ham_color = (ham_color & 0x03FFFF) | val << 18; break;  /* red   */
                default: ham_color = (ham_color & 0xFF03FF) | val << 10; break;  /* green */
                }
            } else {
                switch (ctl) {
                case 0:  ham_color = c->palette[val ^ xor_mask]; break;
                case 1:  ham_color = (ham_color & 0xFFFF00) | val * 0x11; break;
                case 2:  ham_color = (ham_color & 0x00FFFF) | (uint32_t)(val * 0x11) << 16; break;
                default: ham_color = (ham_color & 0xFF00FF) | (uint32_t)(val * 0x11) << 8; break;
                }
            }
            color = ham_color;
        } else if (dpf) {
            unsigned pf1 = 0, pf2 = 0;
            for (int p = 0; p < planes; p++) {
                unsigned bit = (idx >> p) & 1;
                if (p & 1) pf2 |= bit << (p >> 1); else pf1 |= bit << (p >> 1);
            }
            int pf2_first = (c->regs[R_BPLCON2 >> 1] & 0x40) != 0;
            opaque = (uint8_t)((pf1 ? 1 : 0) | (pf2 ? 2 : 0));
            if (pf2 && (pf2_first || !pf1)) color = c->palette[(pf2 + pf2_offset) & 0xFF];
            else color = c->palette[pf1];
        } else if (ehb && (idx & 0x20)) {
            uint32_t base = c->palette[(idx & 0x1F) ^ (xor_mask & 0x1F)];
            color = (base >> 1) & 0x7F7F7F;
        } else {
            color = c->palette[(idx ^ xor_mask) & 0xFF];
        }
        for (int k = 0; k < px_w; k++) {
            int x = x0 + i * px_w + k;
            if (x >= hmin && x < hmax && x >= 0 && x < DISPLAY_W) {
                row[x] = color;
                if (pfm) pfm[x] = opaque;
            }
        }
    }
}

void display_line(amiga_t *a)
{
    custom_t *c = &a->custom;
    int y = (int)c->vpos - DISPLAY_Y0;
    uint32_t *row = (a->framebuffer && y >= 0 && y < DISPLAY_H) ? a->framebuffer + y * DISPLAY_W : 0;

    uint16_t con0 = c->regs[R_BPLCON0 >> 1];
    int planes = ((con0 >> 12) & 7) | ((con0 & 0x10) ? 8 : 0);
    if (planes > 8) planes = 8;
    int in_v = c->vpos >= c->diw_vstart && c->vpos < c->diw_vstop;
    int dma = (c->dmacon & DMA_EN) && (c->dmacon & DMA_BPL) && in_v && planes;
    int hmin = ((int)c->diw_hstart - DISPLAY_X0) * 2, hmax = ((int)c->diw_hstop - DISPLAY_X0) * 2;

    /* pfm (which playfields are opaque) is only needed under sprites. */
    static uint8_t pfm_buf[DISPLAY_W];
    int sprites = 0;
    for (int i = 0; i < 8; i++) sprites |= c->spr[i].armed;
    uint8_t *pfm = row && sprites ? pfm_buf : 0;
    if (row) {
        uint32_t border = c->palette[0];
        for (int x = 0; x < DISPLAY_W; x++) row[x] = border;
        if (pfm) memset(pfm, 0, sizeof pfm_buf);
    }
    if (dma) bitplanes(a, row, pfm, planes, hmin, hmax);
    if (!pfm) return;
    /* Sprites show inside the display window, or everywhere with BRDSPRT. */
    int brdsprt = (c->regs[R_BPLCON3 >> 1] & 2) && (con0 & 1);
    if (in_v || brdsprt) sprite_render(a, row, pfm, hmin, hmax);
}
