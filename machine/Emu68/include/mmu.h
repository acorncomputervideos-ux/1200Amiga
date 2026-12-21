/*
    Copyright © 2020 Michal Schulz <michal.schulz@gmx.de>
    https://github.com/michalsc

    This Source Code Form is subject to the terms of the
    Mozilla Public License, v. 2.0. If a copy of the MPL was not distributed
    with this file, You can obtain one at http://mozilla.org/MPL/2.0/.
*/

#ifndef _MMU_H
#define _MMU_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* Where RAM begins. On a Raspberry Pi at 0; on the THEA1200 at 1 GB, and what
   the Amiga sees at address x lies at EMU68_RAM_BASE + x (docs/THEA1200.md).
   EMU68_LOW_VIRT: the same memory in the kernel's map of all physical memory.
   EMU68_LOW_END: end of the RAM that graphics and Chip RAM may come from. */
#ifdef AGA_H6
#define EMU68_RAM_BASE  0x40000000
#define EMU68_LOW_END   0x60000000
#else
#define EMU68_RAM_BASE  0
#define EMU68_LOW_END   0x40000000
#endif
#define EMU68_LOW_VIRT  (0xffffff9000000000ull + EMU68_RAM_BASE)

void mmu_init();
uintptr_t mmu_virt2phys(uintptr_t addr);
void mmu_map(uintptr_t phys, uintptr_t virt, uintptr_t length, uint32_t attr_low, uint32_t attr_high);
void mmu_unmap(uintptr_t virt, uintptr_t length);

#ifdef __cplusplus
}
#endif

#endif /* _MMU_H */