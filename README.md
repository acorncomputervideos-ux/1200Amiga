# 1200Amiga

[Pi4000](https://github.com/acorncomputervideos-ux/pi4000) for the **THEA1200**
(Retro Games, 2026; Allwinner H6): the Amiga without Linux underneath, with a
68040 JIT and an AGA chipset of its own.

**State: early. It runs in QEMU. Nobody has started it on a real THEA1200 yet.**

| | |
|---|---|
| Start, memory, four cores, 68040 JIT, AGA | works in QEMU |
| AROS (built in), Kickstart 1.3, 3.0, 3.1 | start in QEMU, up to their start screens |
| Settings (F11), keys typed on the serial console | work in QEMU |
| Picture on the THEA1200's HDMI | written, takes over what U-Boot shows; tested against a register model only |
| USB keyboard, mouse, hubs, unplugging and plugging in | work in QEMU; the THEA1200's own USB clocks and power are written from Linux's drivers, untested |
| USB joysticks and gamepads | written, reports checked in a test on the PC; QEMU has none |
| Saving, on a USB stick with a folder `amiga` | works in QEMU |
| Sound | **missing** |

So this is something to try with a serial adapter, not a replacement for the
THEA1200's own software. How to build and test it, how to start it from memory
without writing to the machine, and what is left to do:
[docs/THEA1200.md](docs/THEA1200.md).

```
PI=h6 scripts/build-kernel.sh && scripts/make-thea1200.sh   # files for a USB stick
scripts/test-thea1200-qemu.sh                               # try it in QEMU
scripts/test-thea1200-usb-qemu.sh                           # its USB
```

Another way into the same case, still an idea: a board of the same shape for a
Raspberry Pi Compute Module 4, [docs/CM4-BOARD.md](docs/CM4-BOARD.md). Its USB driver
is written and works in QEMU (`scripts/test-cm4-usb-qemu.sh`), untested on a module.
Another version of the board, for a Tang Nano 20K with NanoMig in place of Pi4000:
[hardware/tang-board](hardware/tang-board/README.md), a draft without tracks.

Everything else is Pi4000 as it was, for the Raspberry Pi 3, 4 and 500:
[README-Pi4000.md](README-Pi4000.md). Licences are those of Pi4000; every file
keeps its notice.

Kickstart ROMs are copyrighted and not part of this repository.
