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

Power on and press a key during U-Boot's autoboot countdown to get the `=>`
prompt.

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

## 3. Expected output

```
1200Amiga 0.1.0 - bare-metal A1200 emulator
Platform: THEA1200 (Allwinner H6), timer 24000000 Hz

Kickstart: Kickstart 3.1 (40.68), exec 40.68, 512 KB, SSP=$11144ef9 PC=$00f800d2

Self-test:
  [ ok ] reset SSP read through ROM overlay
  ...
All checks passed. Halting.
```

Then power-cycle the machine.

## Not yet checked on real hardware

The image has been tested in QEMU only. These assumptions still need checking
on a real THEA1200:

* U-Boot enters at EL2 with UART0 already set up at `0x05000000`
  (true of mainline U-Boot on the H6).
* Whether the stock U-Boot was built with USB and FAT support (`help usb`).
* That nothing above `0x40000000` + 128 MB is reserved by the vendor ATF.

If you try it, please report the console output.
