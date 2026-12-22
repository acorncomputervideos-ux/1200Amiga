# CM4 board for the THEA1200 case: circuit and board

**Draft 1. Never built. Somebody who has made a Compute Module 4 board must
check it before money is spent.** What the board is for, and its shape:
[docs/CM4-BOARD.md](../../docs/CM4-BOARD.md).

- `cm4-board.pdf`: the drawing, six pages
- `cm4-board.kicad_pro`: open this in KiCad 7 or later
- `make_schematic.py`: made the drawing from lists of parts and nets, with
  KiCad 7's symbol libraries. Once the drawing is edited in KiCad, do not run
  it again: it overwrites the `.kicad_sch` files.
- `cm4-board.kicad_pcb`, `cm4-board-placement.pdf`: the board in real size, with a place for
  every part. **No tracks yet**
- `make_board.py`: made the board and the paper template from one table of sizes and one of
  places. To correct a size, change it there. Do not run it again once parts are moved or tracks
  drawn in KiCad
- `own.pretty`, `own.kicad_sym`: symbols and the module's footprint, from the datasheets

Nets are joined by name, not by long lines: the same name is the same wire, on
all pages.

## Checked

- KiCad 9's electrical rules check: no errors, no warnings
- all 637 pins of the 109 parts are on the net they were meant for
- module pins against its datasheet; power, ground, HDMI and card also against
  the netlist of Raspberry Pi's own CM4 IO board: the same, except pin 101
  (USB_OTG_ID), which is grounded here on purpose to make the port a USB host
- hub and button chip pins against their datasheets
- the pad numbers of every footprint that is chosen
- the outline, laid over the photo of the original board: screws, case pins, sockets and
  button land on the original ones. The module fits between them
- the module's 200 contacts are where Raspberry Pi's own footprint has them
- the board: every part has its place and none overlaps another, all on the top side, nothing
  under the module. Same parts and nets as the circuit. Capacitors within 4 mm of the hub's
  supply pins; the HDMI pairs are in the same order at module, protection and socket

That says the drawing is consistent. It does not say that the board works.

## Open

| What | Where |
|---|---|
| Keyboard ribbon: the order is known from the labels on the keyboard's board (5V, 5V, D-, D+, GND, GND). Open: which side of the ribbon has the contacts, so which type of plug (the one drawn is a placeholder). **The wrong way round it can destroy the keyboard** | J14, page 6 |
| Lights: order known (LED1, LED2, LED3, GND, supply; 1.25 mm). Open: exact plug (the one drawn is a placeholder), and the voltage of the supply | J5, page 3 |
| HOME button: goes to the keyboard's board, nothing needed here. Open: which key it sends | software |
| Size of the board: 0.3 mm error expected, to be measured on the real thing | outline |
| Height of the button and sockets, length of the button's plunger, card holder | SW1, J9 to J13, J8 |
| USB-C socket: its legs come within 0.3 mm of the board's edge; ask the maker, or take a longer type | J1 |
| Height of the module above the board, and free space in the case | M1 |
| Tracks: four layers, pairs of 90 ohm (USB) and 100 ohm (HDMI), wide copper for 5 V. The module's USB pair to the hub is long, about 80 mm | board |
| Hub: size of the metal pad under the chip | U6, page 5 |
| Heat of the 3.3 V regulator, 0.8 W at most | U2, page 2 |
| Pi4000 must learn to answer the off button (GPIO27 low: finish writing, then GPIO17 high) and to drive the lights (GPIO23 to 25) | software |
| Prices, and whether the parts can be bought | all |

## GPIO

| GPIO | Use |
|---|---|
| 14, 15 | serial, for testing |
| 17 | high: switch the board off |
| 23, 24, 25 | lights 1, 2, 3 |
| 27 | low while the ON/OFF button is pressed |
