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
| USB: keyboard, mouse, joystick, stick | **missing** - only the serial console works as a keyboard |
| Sound | **missing** |
| Saving | **missing** - the "SD card" is a disk image in memory |

So this is something to try with a serial adapter, not a replacement for the
THEA1200's own software. How to build and test it, how to start it from memory
without writing to the machine, and what is left to do:
[docs/THEA1200.md](docs/THEA1200.md).

```
PI=h6 scripts/build-kernel.sh && scripts/make-thea1200.sh   # files for a USB stick
scripts/test-thea1200-qemu.sh                               # try it in QEMU
```

Everything else is Pi4000 as it was, for the Raspberry Pi 3, 4 and 500:
[README-Pi4000.md](README-Pi4000.md). Licences are those of Pi4000; every file
keeps its notice.

Kickstart ROMs are copyrighted and not part of this repository.
