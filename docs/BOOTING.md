# Booting on THEA1200

The emulator runs from RAM. It is loaded from the U-Boot prompt on the serial
console and **does not modify the internal NAND**. A power cycle returns you to
the stock firmware.

> Do this at your own risk. Opening the case and soldering to test points may
> void your warranty. Don't run `saveenv`, and don't run any `nand`, `mtd`,
> `erase` or `write` command: the only writes these steps make are to RAM.
> Use a proper 5 V / 3 A USB-C supply: underpowered supplies have been linked
> to failed firmware updates on this machine.

## 1. Serial console

The H6 UART0 (115200 8N1, **3.3 V**) is the console that the community has used
to reach U-Boot and a root shell. Connect a 3.3 V USB-serial adapter (TX, RX,
GND only; do not connect its VCC). A 5 V adapter can damage the SoC.

Hold `s` while powering on to stop U-Boot at its `=>` prompt (this is how the
community [thea1200_dump](https://github.com/DIYTechnologist/thea1200_dump)
project gets there; it uses 115200 8N1 with no flow control).

## 2. Load and start

### From a USB stick (FAT32)

Copy `build/h6/amiga1200.bin` and your Kickstart (named `kick.rom`) to the
stick, then:

```
=> usb start
=> fatload usb 0:1 0x40080000 amiga1200.bin
=> fatload usb 0:1 0x48000000 kick.rom
=> go 0x40080000
```

### Over the serial line (if the stock U-Boot has no USB support)

```
=> loady 0x40080000        # send amiga1200.bin with YMODEM from your terminal
=> loady 0x48000000        # send kick.rom (takes about a minute at 115200)
=> go 0x40080000
```

`booti 0x40080000 - ${fdtcontroladdr}` also works: the image has an arm64 Image header.

The addresses are fixed for now:

| Address      | Contents                                   |
|--------------|--------------------------------------------|
| `0x40080000` | emulator image (code, data, 2 MB chip RAM) |
| `0x48000000` | Kickstart ROM, 256 KB or 512 KB            |
| `0x48080000` | optional extended ROM, 512 KB (AROS's `aros-ext.bin`) |
| `0x481ffff0` | size of the ADF, 32-bit: must read 901120 for the disk to count |
| `0x48200000` | optional ADF floppy image for DF0, 901,120 bytes |

To put a disk in DF0, load it after the ROM and store its size in front of
it (the size word stops a stale image left in RAM from being used):

```
=> fatload usb 0:1 0x48200000 disk.adf
=> mw.l 0x481ffff0 ${filesize}
```

The disk is writable while the emulator runs, but changes are not saved
anywhere yet: there's no storage driver.

Without a Kickstart, the built-in 68k test program runs instead and the
console reports how fast the emulator is running compared with a real
A1200. That is the most useful first test on real hardware.

## 3. Expected output

With no ROM loaded:

```
1200Amiga 0.3.0 - bare-metal A1200 emulator
Platform: THEA1200 (Allwinner H6), timer 24000000 Hz, MMU+caches on

No Kickstart at the load address (see docs/BOOTING.md).
Using the built-in test program instead.
...
Running the built-in 68k test program for 1 s of A1200 time...
  [ ok ] overlay dropped, RESET instruction restored it
  [ ok ] FPU instruction trapped (68EC020 has no FPU)
  [ ok ] 50 Hz vertical blank interrupts (level 3)
  [ ok ] 100 Hz CIA-A timer interrupts (level 2)
  ...
  50 frames (1000 ms of A1200 time) took ... ms: ...% of real speed

All checks passed. Halting.
```

With a ROM it runs for 12 seconds of A1200 time (enough for Kickstart 3.x
to reach its "insert disk" screen), or 90 seconds with a disk, printing the
speed every 4 seconds, then the CPU registers and the drive's position.
There is no HDMI output yet.

Then power-cycle the machine.

## Not yet checked on real hardware

The image has been tested in QEMU only. These assumptions still need checking
on a real THEA1200:

* U-Boot enters at EL2 with UART0 already set up at `0x05000000`
  (true of mainline U-Boot on the H6).
* Whether the stock U-Boot was built with USB and FAT support (`help usb`).
* That nothing above `0x40000000` + 128 MB is reserved by the vendor ATF.

If you try it, please report the console output.
