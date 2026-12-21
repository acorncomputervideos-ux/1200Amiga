/* cm4_usb.h - what h6_usb.c needs to know about its board, for cm4_usb.c.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef CM4_USB_H
#define CM4_USB_H
#include "aga_glue.h"
/* the 2 MB that bm_xhci.c describes: uncached, address = physical address.
   Its last 4 KB are the mailbox bounce (aga_hvs.c). */
static uintptr_t cm4_dma;
#define DMA_VA           cm4_dma
#define H6_USB_DMA       cm4_dma
#define H6_USB_DMA_SIZE  (BM_XHCI_DMA_SIZE - 4096u)
#define H6_PHYS(x)       ((uintptr_t)(x))       /* the registers are mapped where start_rpi64.c put them */
#endif
