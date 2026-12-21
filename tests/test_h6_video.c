/* machine/arm/h6_video.c on the PC: what it writes to the H6's display engine
 * (nothing else runs that part - QEMU has no H6), and how it draws a display
 * list. The registers are an array; no real hardware is involved.
 * SPDX-License-Identifier: GPL-2.0-only */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* in place of h6.h */
#define PI500_H
static uint8_t *ram, io[0x500000];
static uint32_t regs[0x7000000 / 4];
#define PI500_IO    ((uintptr_t)io)
#define H6_PHYS(x)  ((uintptr_t)ram + ((uintptr_t)(x) - 0x40000000u))
#define H6_VIDEO    0x49000000
#define H6_LOGO     0x4a7c0000
#define H6_CCU      0x03001000ul
#define H6_DE_CLK   0x01000000ul
#define H6_MIXER0   0x01100000ul
#define H6_TCON_TV  0x06515000ul
struct pi500_screen { uintptr_t base; uint32_t w, h, pitch; int bytes; int channel; };
struct pi500_screen pi500_screen;
static uint32_t h6_rd(uintptr_t a) { return regs[a / 4]; }
static void h6_wr(uintptr_t a, uint32_t v) { regs[a / 4] = v; }
static void kprintf(const char *f, ...) { (void)f; }
static void arm_flush_cache(uintptr_t a, uint32_t n) { (void)a; (void)n; }
static void arm_dcache_invalidate(uintptr_t a, uint32_t n) { (void)a; (void)n; }
#include "h6_video.c"

static int bad;
#define EXPECT(c) do { if (!(c)) { printf("line %d: %s\n", __LINE__, #c); bad = 1; } } while (0)
static void put(uint32_t word, uint32_t v) { *(uint32_t *)(io + 0x404000 + 4 * word) = __builtin_bswap32(v); }
static uint32_t shown(uint32_t x, uint32_t y)
{ return ((uint32_t *)H6_PHYS(regs[(H6_MIXER0 + 0x1810) / 4]))[y * out_w + x]; }

int main(void)
{
    ram = calloc(1, 0x20000000);
    /* no clocks: no picture, and no register behind the clocks touched */
    h6_video_init();
    EXPECT(!have_display && pi500_screen.w == 1280 && !regs[H6_MIXER0 / 4 + 2] && !h6_video_frame());

    /* U-Boot's 1080p picture, on the video channel */
    regs[(H6_CCU + 0x60c) / 4] = regs[(H6_CCU + 0xb9c) / 4] = 0x10001;
    regs[(H6_CCU + 0x600) / 4] = regs[(H6_CCU + 0xb80) / 4] = 0x80000000u;
    regs[H6_DE_CLK / 4] = regs[H6_DE_CLK / 4 + 1] = regs[H6_DE_CLK / 4 + 2] = 1;
    regs[(H6_TCON_TV + 0x90) / 4] = 0x80000000u;
    regs[(H6_TCON_TV + 0x94) / 4] = 1919u << 16 | 1079u;
    regs[H6_MIXER0 / 4] = 1;
    regs[(H6_MIXER0 + 0x1000) / 4] = 0xff008001u;
    h6_video_init();
    EXPECT(have_display && pi500_screen.w == 1920 && pi500_screen.h == 1080 && pi500_screen.pitch == 3840);
    EXPECT(!(regs[(H6_MIXER0 + 0x1000) / 4] & 1));                      /* the video channel off */
    EXPECT(regs[(H6_MIXER0 + 0x1800) / 4] == 0xff000703u);              /* channel 1 on */
    EXPECT(regs[(H6_MIXER0 + 0x1804) / 4] == (1079u << 16 | 1919u));
    EXPECT(regs[(H6_MIXER0 + 0x180c) / 4] == 7680);
    EXPECT(regs[(H6_MIXER0 + 0x1888) / 4] == (1079u << 16 | 1919u));
    EXPECT(regs[(H6_MIXER0 + 0x0880) / 4] == 1 && regs[(H6_MIXER0 + 0x0800) / 4] == 0x101);
    EXPECT(picture(2) + 1920 * 1080 * 4 <= H6_LOGO);

    /* a 2x scaled RGB565 picture, and over it a half transparent square */
    uint16_t *a = (uint16_t *)H6_PHYS(0x4c000000);
    for (int y = 0; y < 100; y++) for (int x = 0; x < 200; x++) a[y * 256 + x] = __builtin_bswap16(y == 50 ? 0x001f : 0xf800);
    uint32_t *b = (uint32_t *)H6_PHYS(0x4d000000);
    for (int i = 0; i < 64 * 16; i++) b[i] = 0x8000ff00u;
    *(uint32_t *)(io + 0x400110) = __builtin_bswap32(0x20);
    const uint32_t list[] = {
        1u << 30 | 9u << 24 | 3u << 18 | 4, 40u << 16 | 100, 0, 199u << 16 | 399, 99u << 16 | 199, 0, 0, 0x4c000000, 512,
        1u << 30 | 8u << 24 | 1u << 15 | 1u << 13 | 7, 60u << 16 | 120, 0, 15u << 16 | 63, 0, 0, 0x4d000000, 256,
        0x80000000u };
    for (unsigned i = 0; i < sizeof list / 4; i++) put(0x20 + i, list[i]);
    uint32_t before = regs[(H6_MIXER0 + 0x1810) / 4];
    EXPECT(h6_video_frame() == 1);
    EXPECT(h6_video_frame() == 1 && regs[(H6_MIXER0 + 0x1810) / 4] != before && regs[(H6_MIXER0 + 8) / 4] == 1);
    EXPECT(shown(100, 40) == 0xffff0000u && shown(499, 239) == 0xffff0000u);
    EXPECT(!(shown(99, 40) & 0xffffff) && !(shown(500, 40) & 0xffffff) && !(shown(100, 39) & 0xffffff) && !(shown(100, 240) & 0xffffff));
    EXPECT(shown(300, 140) == 0xff0000ffu && shown(300, 141) == 0xff0000ffu && shown(300, 142) == 0xffff0000u);
    EXPECT(shown(120, 60) == 0xff7e8000u || shown(120, 60) == 0xff7f8000u || shown(120, 60) == 0xff7e8100u || shown(120, 60) == 0xff7e7f00u);
    EXPECT(shown(183, 75) == shown(120, 60) && shown(184, 75) == 0xffff0000u && shown(120, 76) == 0xffff0000u);

    /* lists that must not be drawn: outside RAM, off the screen, cut off */
    put(0x27, 0x10000000);  EXPECT(h6_video_frame() == 0); put(0x27, 0x4c000000);
    put(0x21, 1080u << 16); EXPECT(h6_video_frame() == 0); put(0x21, 40u << 16 | 100);
    put(0x20, 0);           EXPECT(h6_video_frame() == 0); put(0x20, list[0]);
    EXPECT(h6_video_frame() == 1);
    puts(bad ? "FAILED" : "ok");
    return bad;
}
