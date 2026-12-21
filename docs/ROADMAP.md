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
- [x] Host unit tests and a self-test at boot

## Milestone 2: run ROM code (done)

- [x] MMU identity map with caches on; EL2 to EL1 drop; U-Boot `go` safe
- [x] 68EC020 from Musashi (MIT), generated opcode tables, small libc shim
- [x] Autovectored interrupts from Paula's INTENA/INTREQ; RESET instruction
- [x] Copper (line granularity, including the line-255 WAIT idiom)
- [x] Blitter: area mode, shifts, masks, descending, fill, line mode, BZERO
- [x] Bitplane renderer: 1-8 planes, lores/hires, EHB, HAM6/HAM8, dual
      playfield, scroll, AGA palette with banks, BPLCON4, FMODE
- [x] Extended ROM at `$E00000`; AROS boots to its boot screen
- [x] Empty DF0 (select, motor, stepping, /TK0, /CHNG) and a floating IDE
      bus, so Kickstart's trackdisk and scsi.device find no disk or drive
- [x] Kickstart 3.0 and 3.1 reach the "insert disk" animation
- [x] Floppy: ADF images encoded to real AmigaDOS MFM tracks on demand,
      Paula disk DMA (read, write, WORDSYNC), index pulse on CIA-B FLAG,
      /CHNG, write-protect, written tracks decoded back into the ADF.
      Kickstart 3.1 boots the AROS boot floppy to a shell
- [x] 159 host unit checks, including a real 68k test program

Known shortcuts to revisit: blits finish instantly, the copper and display
work a line at a time (no mid-line effects), CPU timing ignores chip-bus
contention, and Musashi's 68020 cycle counts are approximate.

## Milestone 3: picture on THEA1200

- [ ] H6 display: DE3 mixer + DesignWare HDMI, 720p50 (find out first whether
      the stock U-Boot already starts HDMI and leaves a framebuffer we can reuse)
- [x] Sprites: DMA with reuse down the screen, manual mode, attached pairs,
      AGA 32/64-pixel widths, colour banks, playfield priority, BRDSPRT
- [ ] Sprite collisions (CLXDAT reads "none"), SSCAN2, interlace, superhires
- [ ] Display on core 1, fed line by line from core 0

## Milestone 4: input and storage

- [ ] USB host (EHCI/OHCI) on core 3: HID keyboard (THEA1200's own keyboard is
      a USB device inside the case), the mouse and gamepad
- [x] Mouse counters (JOY0DAT, JOYTEST), left/right buttons, port 2 fire;
      scripted moves and clicks on the host build
- [x] Amiga keyboard protocol through CIA-A's serial port: rotated and
      inverted codes, the KDAT handshake, power-up stream, lost-sync
      recovery, Caps Lock latching, Ctrl-Amiga-Amiga reset; USB HID usage
      to Amiga key table; scripted typing on the host build
- [ ] Joystick directions; THEA1200's own keys (Help, the extra keys) to
      be checked against its USB descriptors on the device
- [ ] Floppy: DF1-DF3, ADF loading from USB storage, disk swapping from a menu,
      extended ADF/IPF for copy-protected games
- [ ] Gayle IDE with HDF images; USB mass storage + FAT32 to read them

## Milestone 5: sound

- [x] Paula 4-channel audio: DMA with block interrupts, manual (AUDxDAT)
      mode, period and volume, channels 0/3 left and 1/2 right, mixed to
      48 kHz stereo with a box filter, the LED low-pass filter (CIA-A PA1)
- [ ] ADKCON period/volume modulation; audio DMA timing inside a line
- [ ] Mixing on core 2, out over HDMI audio

## Milestone 6: speed

- [ ] 68020 JIT to AArch64
- [ ] Cycle-exact mode for demos, fast mode for games
- [ ] Boot menu: pick ADF/HDF/WHDLoad, per-game settings
- [ ] Optional: install as a separate boot entry, still without touching the
      stock firmware partition
