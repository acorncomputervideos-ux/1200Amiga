# For the reviewer

Draft 1, drawn by an AI from datasheets, photos and calculations; no human engineer has looked at it and
nothing has been built. Please do not assume that anything below is right.

Files: `tang-board.pdf` (circuit), `tang-board.kicad_pro` (KiCad 7 or later), `parts-list.csv`.
Four layers, 1.6 mm: parts and fast pairs / ground / 5 V, with 3.3 V round the hub and ground at the
HDMI crossing / other lines. Smallest track 0.12 mm, distance 0.15 mm, hole 0.2 mm in a 0.45 mm via;
at the micro HDMI socket J6 0.1 mm, 0.1 mm and a 0.4 mm via.

1. **Power in** (page 2). USB-C with 5.1 k on each CC pin, LTC2954-2, P-channel DMP3013SFV with soft start
   (C2, C3, R4). KILL is pulled up by R5 to VBUS_IN (the chip ignores it for the first 512 ms). Pins, limits and times agree with the datasheet (2954fa) and that of Q1. Is the inrush into the 200 uF at C5 and C6 acceptable?
2. **LM66100** U5, U19 (page 3): CE joined to VOUT to block reverse current, as in the datasheet; pins agree. It only closes at a reverse
   current of 0.5 A (typical) to 1 A. If a module is joined to a computer while the board runs, the board may stay on after the button
   says off. With the board off it blocks, but a module that is on then meets signal pins of one that is off. Is the warning on page 3 enough?
3. **Tang Nano 20K**: Sipeed's circuit (board 3921, rev. 1.22) shows its 5 V pin directly on its +5V line, which feeds its regulators,
   and its own USB-C behind a 2 A fuse on the same line; so U5 feeds it there. The pins used agree. Rows 20.32 mm apart?
4. **HDMI** (page 4): micro socket J6 to big socket J7, about 55 mm; pairs change layer twice, at J6 in the strip beside its pins; 0.12 mm wide, 0.18 mm apart, aiming at 100 ohm with 0.1 mm
   to the next layer. DDC and hot plug go straight through, without protection. The 5 V comes through a diode (D5) on the Tang Nano, without a fuse.
5. **USB2517** (page 5): pins and straps were compared with the datasheet (DS00001598C), and 1 M across the crystal (R18) added after
   Microchip's checklist (DS00004211A). Open: crystal load, size of the metal pad, 100 uF ceramic at each socket (less at 5 V; the
   checklist draws 150 uF), VBUS_DET fixed at 3.3 V (allowed, not recommended), no 15 k pull-downs on the Pico's side of the upstream port.
   Its upstream port is driven at 12 Mbit/s by the Pico, by GP2 and GP3 through 27 ohm, or by a cable at J3.
6. **AZ1117CH** U2, chosen because it allows ceramic capacitors at its output (the AMS1117 was not confirmed). The hub needs at most
   270 mA at full speed: about 0.5 W, more with the lights at 3.3 V. Is the copper round it enough?
7. **USB-C socket** J1: its legs come within 0.3 mm of the edge of the board.
8. Closer than the recommended room for assembly: J5 and the front socket of the Pico, J14 and U2, J6 and the front socket of the Pico.
9. **Lights** (page 3): U20 (74LVC86) turns the levels round with J16; J15 chooses 3.3 V or 5 V, through F1 (100 mA).
   With 5 V the outputs only reach 3.3 V: may a light glow when it should be off?
10. Widths of the 5 V paths at 3 A. Calculated loss in the copper about 20 mV; heat was not calculated.

What must be measured on the real machine is in [README.md](README.md) under "Open".
