# Architecture

## Goals

1. Run AGA software at a steady 50 Hz on THEA1200, including the titles that
   stutter on the stock firmware (Top Gear 2, Jim Power, Risky Woods, ...).
2. Boot in about a second, without Linux, SDL or a compositor in the way.
3. Keep the emulator core portable and testable on a PC.

## Layers

```
+--------------------------------------------------------------+
| kernel/   boot, frame loop, scheduling across cores           |
+-------------------------------+------------------------------+
| core/  (portable C, no I/O)   | platform/  (one per target)  |
|  memory.c   24-bit bus        |  h6/        THEA1200          |
|  cpu.c      Musashi 68EC020   |  qemu-virt/ development       |
|  custom.c   register file     |  host/      Linux tests       |
|  copper.c   copper            |  common/    AArch64 entry,    |
|  blitter.c  blitter           |             MMU, timer, link  |
|  display.c  Lisa: bitplanes   |                               |
|  cia.c      2x 8520           |  libc/      for Musashi       |
|  gayle.c    IDE/PCMCIA/ID     |                               |
|  rom.c      Kickstart checks  |                               |
+-------------------------------+------------------------------+
```

`core/` never touches real hardware. It only sees `kprintf` and memory it
is given, so every piece of chipset behaviour can be unit-tested on a PC
(`make test`) before it runs on the device.

## Emulated machine (A1200, PAL)

| Part        | Emulation                                                  |
|-------------|------------------------------------------------------------|
| CPU         | 68EC020 at 14.18 MHz, 24-bit addresses (Musashi)           |
| Chip RAM    | 2 MB at `$000000`; ROM overlays `$0` until CIA-A PA0 drops |
| Kickstart   | 512 KB at `$F80000` (a 256 KB ROM is mirrored)             |
| Extended ROM | optional 512 KB at `$E00000` (AROS)                       |
| CIA-A / B   | `$BFE001` odd bytes, INT2 / `$BFD000` even bytes, INT6     |
| Custom      | `$DFF000`; Alice ID `$22` (PAL), Lisa ID `$F8`             |
| Gayle       | ID `$D0` at `$DE1000`; IDE at `$DA0000`                    |
| Timing      | 313 lines x 227 colour clocks, E clock = CPU / 20          |

## Frame loop

Everything currently runs on core 0, one raster line at a time:

1. At line 0 the copper restarts at COP1LC; it then runs until it reaches a
   WAIT for a later line.
2. The CPU runs for one line's worth of cycles (908 at 14 MHz). Writes to
   INTENA/INTREQ end its timeslice, so interrupt changes are seen before
   its next instruction.
3. CIA timers advance by the E-clock ticks of that line.
4. The display renders the line into the framebuffer.
5. VERTB, CIA interrupts and the TOD clocks are updated.

## Planned use of the four Cortex-A53 cores

| Core | Job                                                              |
|------|------------------------------------------------------------------|
| 0    | 68020 (interpreter first, then a JIT to AArch64) and the chipset bus |
| 1    | Display: turning bitplanes and sprites into pixels, line by line, from a queue core 0 fills |
| 2    | Paula audio mixing and resampling to the HDMI/I2S rate           |
| 3    | USB host (keyboard, mouse, gamepad), storage, floppy/IDE images  |

Cores will talk through single-producer/single-consumer ring buffers in
shared memory. The MMU is already on with DRAM mapped inner-shareable
write-back, which that needs.

## Hardware notes: Allwinner H6

| Block      | Address      | Use                                           |
|------------|--------------|-----------------------------------------------|
| DRAM       | `0x40000000` | 512 MB                                        |
| UART0      | `0x05000000` | 16550-style, 32-bit register stride, console  |
| Generic timer | system register | 24 MHz `CNTPCT_EL0`                      |
| DE 3.0     | `0x01000000` | Display engine (mixer, layers)                |
| HDMI       | `0x06000000` | Synopsys DesignWare HDMI TX + Allwinner PHY   |
| USB        | `0x05101000`, `0x05311000` | EHCI/OHCI (USB 2.0)             |

Useful references: the Allwinner H6 User Manual, and the Linux `sun4i-drm`
(DE3, `sun8i_dw_hdmi`) and `ehci-platform` drivers, which document the
register sequences the datasheet leaves out.

## Design decisions

* **C11 and LLVM only.** `clang --target=aarch64-none-elf` cross-compiles with
  no extra toolchain to install.
* **Loaded by U-Boot, never flashed.** The stock firmware stays intact, and
  firmware updates on this machine are irreversible.
* **ROM at a fixed address** until there is a USB storage driver.
* **Musashi before a JIT.** A correct, widely used interpreter is the
  reference a later AArch64 JIT will be checked against.
* **Line-granular chipset first.** Enough for the OS and most games;
  cycle-exact copper/blitter timing can come behind the same interfaces.
