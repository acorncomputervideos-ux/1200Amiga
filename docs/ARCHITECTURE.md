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
|  floppy.c   DF0 mechanics     |                               |
|  mfm.c      AmigaDOS tracks   |                               |
|  disk.c     Paula disk DMA    |                               |
|  sprite.c   sprites           |                               |
|  audio.c    Paula audio       |                               |
|  keyboard.c keyboard protocol |                               |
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
| Floppy      | DF0, 3.5" DD, 80 cylinders x 2 heads, from an ADF         |

## Input

Each frame the platform reports the buttons held down and how far the
mouse moved (`plat_poll_input`). The core adds the movement to the 8-bit
JOY0DAT counters, which wrap exactly as the hardware's do, so the OS and
games that read the counters directly both work. The left button and the
port 2 fire button are CIA-A PA6 and PA7 (active low); the right button
is POTGOR bit 10. On the host build, `-m` and `-c` script them; on
THEA1200 they will come from the USB mouse and gamepad.

Keys arrive the way they do on a real Amiga: `keyboard.c` plays the part
of the keyboard's microcontroller. It sends one raw code at a time into
CIA-A's serial register (rotated left one bit and inverted, raising the
SP interrupt) and sends nothing more until the computer handshakes by
switching the serial port to output and back, which pulls KDAT low.
Without a handshake for 143 ms it sends $F9 and repeats the code, as the
hardware does. THEA1200's keyboard is a USB device inside the case, so
on the device keys will come from the USB driver as HID usages;
`keyboard_from_hid` turns those into Amiga codes by position.

## Sound

Each channel plays one signed 8-bit sample every AUDxPER colour clocks.
`audio.c` works through a line event by event (a channel's next sample or
the end of an output sample, whichever comes first) and adds level x time
for each side, so every 48 kHz output sample is the average of what Paula
produced during it. That costs a few steps per line instead of one per
colour clock, and keeps high-pitched samples from aliasing badly. The LED
filter is a 2-pole Butterworth low-pass at 3.3 kHz, as on the A1200.
The platform takes the frame's samples after each frame (`plat_audio`);
on THEA1200 they will go to HDMI audio from core 2.

## Floppy

An ADF holds only the 512-byte sectors, so `mfm.c` builds each track the way
trackdisk.device expects to find it: 11 sectors, each with a `$4489 $4489`
sync, an odd/even split header and data with their checksums, followed by
a gap, 6334 words in all. A track is encoded when the head reaches it and
kept until the head moves. Paula's disk DMA (`disk.c`) streams those words
at the real rate, waits for DSKSYNC if WORDSYNC is set, and raises DSKBLK
when the transfer ends. After a write, the track is decoded again and every
sector whose checksums are good is copied back into the ADF.

VHPOSR's horizontal position comes from the CPU cycles already used in the
current line, so busy-waits on it (Kickstart's trackdisk has one) finish.

## Frame loop

Everything currently runs on core 0, one raster line at a time:

1. At line 0 the copper restarts at COP1LC; it then runs until it reaches a
   WAIT for a later line.
2. The CPU runs for one line's worth of cycles (908 at 14 MHz). Writes to
   INTENA/INTREQ end its timeslice, so interrupt changes are seen before
   its next instruction.
3. CIA timers advance by the E-clock ticks of that line.
4. Disk DMA moves the words that pass under the head in that line (about
   two at 300 rpm), and the index pulse sets CIA-B FLAG once a revolution.
   Audio steps each channel through the line's 227 colour clocks and mixes
   them into 48 kHz output samples (about three per line).
5. Sprite DMA fetches control words or a line of data for each of the
   eight sprites, then the display renders the line's bitplanes into the
   framebuffer and draws the armed sprites over them by priority.
6. VERTB, CIA interrupts and the TOD clocks are updated.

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
