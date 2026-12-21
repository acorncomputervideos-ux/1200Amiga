/* h6.h - Pi4000 on the THEA1200 (Allwinner H6, "sun50iw6"), docs/THEA1200.md.
 *
 * The H6 kernel is built with AGA_PI5 and AGA_H6. It answers to the same few
 * functions as the Pi 500 board file, so the shared sources need few changes:
 * pi500.h includes this header instead of its own contents.
 *
 * Addresses: Linux arch/arm64/boot/dts/allwinner/sun50i-h6.dtsi and the
 * drivers next to it; memory size and firmware from a THEA1200 boot log.
 *
 * H6_QEMU: the same kernel on QEMU's "virt" machine. Its RAM begins at the
 * same address, everything else (serial port, picture) differs.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef H6_H
#define H6_H

/* ---- memory: 512 MB from 0x40000000. The device tree (image/thea1200/
   thea1200.dts) lists what Emu68 may have; the rest is here. ------------- */
#define EMU68_RAM_BASE      0x40000000      /* the Amiga's address 0 (mmu.h) */
#define H6_LOADER_AREA      0x41000000      /* where U-Boot puts the initramfs */
/* 0x48000000-0x48ffffff belongs to the firmware (BL31, power controller) */
#define H6_VIDEO            0x49000000      /* three pictures of up to 1080p, 32 bit */
#define H6_LOGO             0x4a7c0000      /* start picture, 16 bit */
#define H6_DUMMY            0x4ac00000      /* 2 MB: stands for every Raspberry Pi device */
#define H6_HVS              0x4ae00000      /* 128 KB: the display list, plain memory here */
#define H6_MBOX             0x4ae20000
#define H6_USB_DMA          0x4ae40000      /* read and written by the USB controllers */
#define H6_USB_DMA_SIZE     0x001c0000
#define H6_RAMDISK          0x50000000      /* the "SD card": a disk image in memory */
#define H6_RAMDISK_MAX      0x04000000      /* 64 MB */
#define H6_VIDEO_BYTES      0x01000000

/* ---- devices, all reached through the map of physical memory ----------- */
#define H6_PHYS(x)          (0xffffff9000000000ul + (uintptr_t)(x))
#ifdef H6_QEMU
#define H6_UART             0x09000000ul    /* PL011 */
#define H6_FWCFG            0x09020000ul
#else
#define H6_UART             0x05000000ul    /* UART0, 16550 with 32 bit registers */
#define H6_CCU              0x03001000ul
#define H6_WDOG             0x030090a0ul
#define H6_R_WDOG           0x07020400ul
#define H6_DE_CLK           0x01000000ul
#define H6_MIXER0           0x01100000ul
#define H6_TCON_TV          0x06515000ul
#endif

#ifndef __ASSEMBLER__
#include <stdint.h>
#define PI500_BOOT_TEXT     0
#define PI500_BOOT_PAUSE    0
#define PI500_QEMU_LISTS    1               /* the HVS is memory: a list counts as taken at once */
#define PI500_IO            0xf2000000ul
#define PI500_MBOX_PHYS     ((uintptr_t)H6_MBOX)

struct pi500_screen { uintptr_t base; uint32_t w, h, pitch; int bytes; int channel; };
extern struct pi500_screen pi500_screen;    /* the start picture; w, h: the display */

/* aga_hdmi.c is compiled but switched off: these only have to exist */
#define PI500_B_DMA         0x7e010000u
#define PI500_B_PV          0x7e420000u
#define PI500_B_HDMI        0x7e700000u
#define PI500_B_HD          0x7e720000u
#define PI500_B_PV_PORT     PI500_B_PV
#define PI500_B_PORT        PI500_B_HDMI
#define PI500_B_CORE        (PI500_B_PORT + 0x1400u)
#define PI500_B_PACKETS     (PI500_B_PORT + 0x3800u)
#define PI500_B_LINE        0x7e400118u

void pi500_tree(void);
void *pi500_tree_at(void *dtree);
void pi500_platform_init(void);
void pi500_screen_map(void);
void pi500_start_core(unsigned core, uintptr_t entry_phys);
void pi500_putc(char c);
void pi500_hold(void);
void pi500_led(int on);

void h6_core_report(unsigned core);
int  h6_getc(void);                         /* -1: nothing */
void h6_psci(uint32_t function) __attribute__((noreturn));
void h6_video_init(void);                   /* finds or makes the display */
int  h6_video_frame(void);                  /* draws the display list; 1: something was drawn */
void h6_usb_quiet(void);                    /* stops what the loader left running */
void h6_usb_start(void);
void h6_usb_poll(void);
uint32_t h6_usb_sectors(void);              /* 0: no stick */
int  h6_usb_xfer(uint32_t lba, uint32_t count, uint8_t *buf, int is_read);
int  h6_sd_is_stick(void);
void h6_keys(void);                         /* serial console -> Amiga keyboard */

/* the registers are little endian, the kernel is not */
static inline uint32_t h6_rd(uintptr_t phys)             { return __builtin_bswap32(*(volatile uint32_t *)H6_PHYS(phys)); }
static inline void     h6_wr(uintptr_t phys, uint32_t v) { *(volatile uint32_t *)H6_PHYS(phys) = __builtin_bswap32(v); __asm__ volatile("dsb sy" ::: "memory"); }
#endif
#endif
