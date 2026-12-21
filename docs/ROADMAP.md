# Roadmap

## Milestone 1: foundations (done)

- [x] Build system: clang/lld for bare-metal AArch64, plus host and QEMU targets
- [x] AArch64 entry with an arm64 Image header (`go` or `booti` from U-Boot)
- [x] UART console on the H6 and on QEMU (PL011), `kprintf`
- [x] Kickstart checks: size, checksum, version, encrypted-image detection
- [x] A1200 24-bit memory map with the ROM overlay driven by CIA-A PA0
- [x] 8520 CIAs: ports, timers A/B, TOD with alarm, ICR
- [x] Custom registers: DMACON/INTENA/INTREQ/ADKCON, VPOSR/VHPOSR, chip IDs
- [x] Interrupt priority decoding (IPL 1-6)
- [x] Gayle ID probe
- [x] Host unit tests (45 checks) and a self-test at boot

## Milestone 2: run Kickstart code

- [ ] MMU identity map with caches on (needed before anything is fast; also
      lets us drop `-mstrict-align`)
- [ ] 68EC020 interpreter. Options: write our own, or start from Musashi
      (MIT licence, supports the 68EC020) and swap in our own later.
- [ ] Exceptions and interrupt acknowledgement wired to `amiga_irq_level`
- [ ] Copper and blitter (Kickstart uses both to draw the boot screen)
- [ ] Goal: Kickstart reaches the "insert disk" animation, checked by dumping
      chip RAM bitplanes over serial

## Milestone 3: picture

- [ ] H6 display: DE3 mixer + DesignWare HDMI, 720p50 (find out first whether
      the stock U-Boot already starts HDMI and leaves a framebuffer we can reuse)
- [ ] AGA bitplanes (1-8 planes, HAM8, EHB, dual playfield), sprites, 24-bit palette
- [ ] Display on core 1, fed line by line from core 0

## Milestone 4: input and storage

- [ ] USB host (EHCI/OHCI) on core 3: HID keyboard, the THEA1200 mouse and gamepad
- [ ] Amiga keyboard protocol via CIA-A serial port, mouse counters, joystick
- [ ] Floppy: ADF images with MFM encoding and disk DMA
- [ ] Gayle IDE with HDF images; USB mass storage + FAT32 to read them

## Milestone 5: sound

- [ ] Paula 4-channel DMA audio, period/volume, filter
- [ ] Mixing on core 2, out over HDMI audio

## Milestone 6: speed

- [ ] 68020 JIT to AArch64
- [ ] Cycle-exact mode for demos, fast mode for games
- [ ] Boot menu: pick ADF/HDF/WHDLoad, per-game settings
- [ ] Optional: install as a separate boot entry, still without touching the
      stock firmware partition
