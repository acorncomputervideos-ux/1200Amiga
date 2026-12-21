# Option study: port Emu68 + AGA-Storm to THEA1200

**Question (user):** instead of finishing our own Musashi-based emulator,
could we port [Pi4000](https://github.com/simplemusic-repo/pi4000) — a
bare-metal Amiga for the Raspberry Pi — to THEA1200's Allwinner H6?

**Short answer:** yes, and it is probably the stronger path. The emulation
core is board-independent and already builds for THEA1200's CPU; the only new
work is an H6 **board-support layer** (clocks/GIC, display, USB, storage),
which is a subset of what our own project needs anyway.

This note records what Pi4000 is, what a port requires, and a **reproducible
build proof** done on 2026-12-21 in the dev container.

---

## What Pi4000 actually is

A bare-metal Amiga (no Linux underneath) on an ARM SoC — the same shape as
this project — but standing on two mature pieces instead of hand-rolled ones:

- **Emu68** (MPL-2.0, Michal Schulz) — a 68040 **JIT**: translates 68k → ARM
  at runtime. A large step up from our Musashi *interpreter* in both speed and
  CPU completeness.
- **AGA-Storm** (GPL-2.0-only, Astair86; contains UAE/WinUAE-derived code) —
  a complete virtual AGA chipset.

So where we have a partial chipset + a slow interpreter, Pi4000 is a finished,
fast A4000 with HDMI, USB, SD, hard-disk and CD support.

## Why a port is realistic

Emu68 is **not** Pi-only. Its supported targets are `raspi64`, `pbpro`,
`rockpro64` and `virt` — i.e. it already runs on **non-Broadcom AArch64**
(Rockchip). The structure splits cleanly:

- **Board-independent (ports unchanged):** the CPU core (`src/M68k_*.c` +
  `src/aarch64/` backend) and AGA-Storm. This is the hard, valuable ~90 %.
- **Per-board (what we would write):** a `start_<board>.c` + `support_<board>.c`
  pair, selected in CMake and driven by a device tree. For `virt` this is
  ~100 lines: MMU maps for peripherals + RAM, and a UART.

A THEA1200 target slots in beside `pbpro` and needs: H6 clocks, GIC, timer
(ARM generic timer — we already use it), then the three real drivers —
**display, USB, storage**.

### The one real shortcut

The H6's HDMI block is a **Synopsys DW-HDMI** controller — the same IP the
Rockchip targets already drive in Emu68. The pixel pipeline in front of it
differs (H6 = Allwinner DE2 + TCON vs. Rockchip VOP), but the HDMI half has
precedent in the tree. USB on the H6 is plain EHCI/OHCI (reachable by
`frf_usb`), and storage can be deferred by handing the Kickstart/HDF in via
the **initrd** path this repo already implements (see `docs/BOOTING.md` and
`src/platform/common/aarch64.c`).

## Caveats worth stating plainly

1. **Big-endian AArch64.** Emu68 runs the ARM core big-endian so memory
   matches the 68k without byte-swapping (`-mbig-endian`, `-Wl,-EB`,
   `elf64-bigaarch64`). The H6's Cortex-A53 supports this. Consequence: our
   existing little-endian `start.S` / `mmu.c` / UART code is **reference
   material, not drop-in** — the port reuses our *hardware knowledge* (H6
   register addresses, clock bring-up, the kexec/initrd delivery path), and
   Emu68 brings its own start/MMU.
2. **GCC required (not clang).** The JIT pins m68k registers to fixed ARM
   registers with `-ffixed-q/v/d<N>`, which clang does not support. A GCC
   AArch64 toolchain able to emit big-endian is mandatory.
3. **Licensing.** AGA-Storm is **GPL-2.0-only** (with UAE/WinUAE code), so any
   port/binary is GPL-2.0 — source must stay open. Fine for homebrew on
   hardware you own; not something that could ship closed.
4. **It emulates an A4000 (68040).** Emu68 can be configured down to
   020/AGA/2 MB chip to behave as an A1200 — a config choice, not a rewrite.

---

## Build proof (reproducible)

The expensive unknown is "does the whole core even build for THEA1200's CPU?"
It does. Built the complete **big-endian** core (JIT + AGA-Storm + capstone +
freestanding C++) with the **stock, apt-installable** GCC in the container —
no Arm GNU toolchain needed for the de-risk.

```sh
# tools
apt-get install -y device-tree-compiler gcc-aarch64-linux-gnu g++-aarch64-linux-gnu
# Ubuntu's LE-only cross package lacks the BE multilib marker; empty is fine:
echo '// empty BE lp64 stub' > /usr/aarch64-linux-gnu/include/gnu/stubs-lp64_be.h

git clone https://github.com/simplemusic-repo/pi4000
cd pi4000/machine/Emu68
cmake -S . -B build/virt \
  -DCMAKE_TOOLCHAIN_FILE=<gcc-be.cmake> \   # aarch64-linux-gnu-gcc, -mbig-endian -ffreestanding
  -DTARGET=virt \
  -DEMU68_SKIP_PPC_ROM=ON \                  # skips the optional PowerPC-toolchain ROM
  -DCMAKE_EXE_LINKER_FLAGS=<be_shim.o>       # see below
cmake --build build/virt -j"$(nproc)"        # -> Emu68.elf (4.2 MB), Emu68.img.gz
```

`gcc-be.cmake` sets the compilers to `aarch64-linux-gnu-{gcc,g++}` with
`-mbig-endian -ffreestanding`. `be_shim.c` (compiled with the same flags)
supplies two things the upstream **`virt` stub** omits:

```c
#include <stdarg.h>
#include <stdint.h>
void vkprintf(const char *restrict f, va_list a);
/* capstone (with _FORTIFY_SOURCE) calls __printf_chk, defined only by the Pi
 * board; route it to Emu68's vkprintf */
void __printf_chk(int flag, const char *restrict f, ...)
{ (void)flag; va_list a; va_start(a,f); vkprintf(f,a); va_end(a); }
/* the virt board has no display; start.c/PPC reference these */
uint16_t *framebuffer = 0; uint32_t pitch = 0, fb_width = 0, fb_height = 0;
```

### Result

- **Compiles clean**, big-endian AArch64 (`Emu68.img` carries a valid arm64
  Image header: `b _start`, text_offset 0x80000, `ARMd` magic, BE flag).
- **Does not boot under `qemu-system-aarch64 -M virt`**: the upstream `virt`
  target is a stub — no display, link symbols missing (patched above), ELF
  entry is high-VA only, and there is no documented QEMU invocation. It spins
  silently in early board bring-up (no exception trace). This is an upstream
  limitation of `virt`, **not** evidence against the port: the real boot
  vehicle is a proper board target, which is the port work itself.

**Conclusion:** the costly, risky part (building the core for this CPU in the
endianness it needs) works today with ordinary tooling. The remaining work is
a focused H6 board-support layer.

## Suggested next steps (if we take this path)

1. Build the maintained **`raspi64`** target and boot it under QEMU's `raspi`
   machine (or on a real Pi) — a *known-good* boot, to see AGA-Storm render.
2. Write a **`thea1200`** board pair (`start_thea1200.c` / `support_thea1200.c`)
   from the `pbpro`/`rockpro64` analogs: H6 clocks, GIC-400, generic timer,
   UART (addresses we already have), RAM map.
3. Hand Kickstart/HDF via the **initrd** path already in this repo; defer the
   MMC driver.
4. Bring up **DW-HDMI** (shared with Rockchip) behind **DE2 + TCON**.
5. **USB** input via `frf_usb` EHCI.

Everything up to step 3 is low-risk and reuses our H6 knowledge; steps 4–5 are
the genuine engineering, and are work our own emulator would also require.
