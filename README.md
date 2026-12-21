# 1200Amiga

A bare-metal Amiga 1200 emulator for **THEA1200**, Retro Games Ltd's full-size
A1200 recreation (Allwinner H6, 4x Cortex-A53, 512 MB). It runs straight on
the hardware with no Linux underneath: U-Boot loads it and it owns the machine.

The aim is to use all four cores and avoid the stock firmware's Linux, SDL and
32-bit Amiberry-Lite layers, so demanding AGA titles run at a steady 50 Hz.

> **Status: milestone 2, plus floppies, sprites, sound, mouse and keyboard.** The
> 68EC020 (Musashi), copper, blitter, an AGA bitplane renderer, the eight
> hardware sprites and Paula's four audio channels run real ROMs: **Kickstart 3.0 (39.106) and 3.1 (40.69)
> reach their "insert disk" animation, and boot ADF floppy images** (read
> and write, real MFM tracks through Paula's disk DMA). Kickstart 3.1 boots
> the AROS boot floppy to an AmigaDOS shell, and with scripted mouse moves
> and clicks a game demo disk plays its first level, with its music, on
> the host build (`-a` records the sound as a WAV file), and typed
> commands run in the AROS shell. There is **no HDMI
> output, HDMI audio or USB input yet**, so on THEA1200 itself you only see
> serial-console output so far. See [docs/ROADMAP.md](docs/ROADMAP.md).

![AROS boot screen rendered by the emulator](docs/images/aros-boot.png)

*AROS 46.12 after 12 seconds of emulated time, rendered by the emulator
(`build/host/amiga1200 -s shot.ppm aros-rom.bin aros-ext.bin`). Kickstart
screenshots aren't included because the ROM artwork is Commodore's.*

![AROS booted from its boot floppy](docs/images/aros-floppy.png)

*The AROS ROMs booting the AROS boot floppy ADF into an AmigaDOS shell,
which then asks for the Live CD (there's no CD drive):
`build/host/amiga1200 -s shot.ppm -d bootdisk-amiga-m68k.adf -t 40
aros-rom.bin aros-ext.bin`.*

## Building

You need `clang`, `ld.lld` and `llvm-objcopy` (any recent LLVM; no separate
cross toolchain), plus `make`, a host C compiler and, for `make run-qemu`,
`qemu-system-aarch64`.

```sh
make            # THEA1200 image   -> build/h6/amiga1200.bin
make test       # host unit tests
make run-qemu   # boot the bare-metal image in QEMU (no hardware needed)
make run-qemu ROM=/path/to/kick.rom ADF=/path/to/disk.adf
make host && ./build/host/amiga1200 -s shot.ppm -d disk.adf /path/to/kick.rom [ext.rom]
```

Without a Kickstart the image runs a built-in 68k test program
([tests/rom/testrom.s](tests/rom/testrom.s)) and reports emulation speed.

Host options:

| Option      | Meaning                                                     |
|-------------|-------------------------------------------------------------|
| `-s file`   | save the last frame as a PPM image                          |
| `-d file`   | insert an ADF (901,120 bytes, DD) in DF0                    |
| `-w`        | write changes back to the ADF (otherwise it is read-only on disk; the emulated disk stays writable) |
| `-t secs`   | run for this many seconds of A1200 time (default 12, or 90 with a disk) |
| `-f n`      | floppy speed multiplier (1 = real 300 rpm)                  |
| `-m secs:dx,dy` | move the mouse dx,dy counts from that time on, 8 counts a frame (repeatable; 1 count is about 1 lores pixel) |
| `-c secs`   | click the left mouse button at that time (repeatable; `20r` right button, `20j` joystick fire) |
| `-k secs:text` | type text from that time on (`\n` Return, `\t` Tab, `\b` Backspace, `\e` Esc; about 25 characters a second) |
| `-K secs:codes` | send raw Amiga key codes in hex, comma-separated, `+80` for a release (e.g. `63,66,67` is Ctrl-Amiga-Amiga) |
| `-a file`   | record the sound as a 48 kHz 16-bit stereo WAV file |
| `-e secs`   | with `-s`, also save a frame every `secs` seconds as `shot-<time>s.ppm` |

`make host` also builds `build/testdisk.adf`, a tiny bootable disk whose boot
block ([tests/rom/bootblock.s](tests/rom/bootblock.s)) paints colour bars.

## Running on THEA1200

See [docs/BOOTING.md](docs/BOOTING.md). The emulator is loaded into RAM from
the U-Boot prompt and **never writes to the internal NAND**: power-cycle and
the stock firmware starts as normal.

## Kickstart

Kickstart ROMs are copyrighted and not included. Use one you are licensed to
use (for example from Amiga Forever, or a dump of a ROM chip you own).
A1200 ROMs are 512 KB: 3.0 (39.106), 3.1 (40.68), 3.1.4 and 3.2.
Encrypted Cloanto images must be decrypted first.

To try it without a Kickstart, use **AROS**, the free (AROS Public
Licence) replacement: `boot/amiga/aros-rom.bin` and `aros-ext.bin` from the
`amiga-m68k-boot-iso` nightly at sourceforge.net/projects/aros. The extended
ROM is mapped at `$E00000`, as UAE does.

## Layout

```
src/core/       the A1200: memory map, CPU glue, CIAs, custom chips, copper,
                blitter, display, Gayle, ROM checks
src/libc/       the few C library pieces Musashi needs on bare metal
third_party/    Musashi 68k core (MIT), see third_party/musashi/README.1200amiga
src/kernel/     boot sequence shared by all platforms
src/lib/        kprintf and freestanding string routines
src/platform/   h6/ (THEA1200), qemu-virt/ (development), host/ (Linux tests),
                common/ (AArch64 entry, link map, generic timer)
tests/          host-side unit tests; tests/rom/ is a 68k test program
docs/           architecture, roadmap, boot instructions
```
