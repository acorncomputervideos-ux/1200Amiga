# CM4 board for the THEA1200 case: the circuit

**Draft 1. Never built. Somebody who has made a Compute Module 4 board must
check it before money is spent.** What the board is for, and its shape:
[docs/CM4-BOARD.md](../../docs/CM4-BOARD.md).

- `cm4-board.pdf`: the drawing, six pages
- `cm4-board.kicad_pro`: open this in KiCad 7 or later
- `make_schematic.py`: made the drawing from lists of parts and nets, with
  KiCad 7's symbol libraries. Once the drawing is edited in KiCad, do not run
  it again: it overwrites the `.kicad_sch` files.

Nets are joined by name, not by long lines: the same name is the same wire, on
all pages.

## Checked

- KiCad 9's electrical rules check: no errors, no warnings
- all 641 pins of the 112 parts are on the net they were meant for
- module pins against its datasheet; power, ground, HDMI and card also against
  the netlist of Raspberry Pi's own CM4 IO board: the same, except pin 101
  (USB_OTG_ID), which is grounded here on purpose to make the port a USB host
- hub and button chip pins against their datasheets
- the pad numbers of every footprint that is chosen

That says the drawing is consistent. It does not say that the board works.

## Open

| What | Where |
|---|---|
| Keyboard ribbon: which of the six contacts is what. **Assumed; wrong can destroy the keyboard** | J14, page 6 |
| Lights: plug, order, and what the fifth wire is | J5, page 3 |
| HOME button: where its wire goes | J6, page 3 |
| Height and shape of the button, USB sockets, card holder | SW1, J9 to J13, J8 |
| Hub: size of the metal pad under the chip | U6, page 5 |
| Heat of the 3.3 V regulator, 0.8 W at most | U2, page 2 |
| Pi4000 must learn to answer the off button (GPIO27 low: finish writing, then GPIO17 high) and to drive the lights (GPIO23 to 25) | software |
| Prices, and whether the parts can be bought | all |

## GPIO

| GPIO | Use |
|---|---|
| 14, 15 | serial, for testing |
| 17 | high: switch the board off |
| 22 | HOME button, low when pressed |
| 23, 24, 25 | lights 1, 2, 3 |
| 27 | low while the ON/OFF button is pressed |
