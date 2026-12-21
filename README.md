# 1200Amiga

A bare-metal Amiga 1200 emulator for **THEA1200**, Retro Games Ltd's full-size
A1200 recreation (Allwinner H6, 4x Cortex-A53, 512 MB). It runs straight on
the hardware with no Linux underneath: U-Boot loads it and it owns the machine.

The aim is to use all four cores and avoid the stock firmware's Linux, SDL and
32-bit Amiberry-Lite layers, so demanding AGA titles run at a steady 50 Hz.

> **Status: milestone 1 (foundations).** The image boots, talks on the serial
> console, validates a Kickstart, and emulates the A1200 memory map, CIAs,
> interrupt logic, beam counter and Gayle ID. There is **no 68020 core,
> video, sound or input yet**, so it does not run Amiga software.
> See [docs/ROADMAP.md](docs/ROADMAP.md).

## Building

You need `clang`, `ld.lld` and `llvm-objcopy` (any recent LLVM; no separate
cross toolchain), plus `make` and a host C compiler.

```sh
make            # THEA1200 image   -> build/h6/amiga1200.bin
make test       # host unit tests
make run-qemu   # boot the bare-metal image in QEMU (no hardware needed)
make run-qemu ROM=/path/to/kick.rom
make host && ./build/host/amiga1200 /path/to/kick.rom
```

`build/host/mkfakerom out.rom` writes a ROM that passes the Kickstart
checks but contains no code, for testing without a real Kickstart.

## Running on THEA1200

See [docs/BOOTING.md](docs/BOOTING.md). The emulator is loaded into RAM from
the U-Boot prompt and **never writes to the internal NAND**: power-cycle and
the stock firmware starts as normal.

## Kickstart

Kickstart ROMs are copyrighted and not included. Use one you are licensed to
use (for example from Amiga Forever, or a dump of a ROM chip you own).
A1200 ROMs are 512 KB: 3.0 (39.106), 3.1 (40.68), 3.1.4 and 3.2.
Encrypted Cloanto images must be decrypted first.

## Layout

```
src/core/       the A1200 itself: memory map, CIAs, custom chips, Gayle, ROM checks
src/kernel/     boot sequence shared by all platforms
src/lib/        kprintf and freestanding string routines
src/platform/   h6/ (THEA1200), qemu-virt/ (development), host/ (Linux tests),
                common/ (AArch64 entry, link map, generic timer)
tests/          host-side unit tests for the core
docs/           architecture, roadmap, boot instructions
```
