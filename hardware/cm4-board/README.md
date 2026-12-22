# CM4 board for the THEA1200 case: circuit and board

**Draft 1. Never built. Somebody who has made a Compute Module 4 board must
check it before money is spent.** What the board is for, and its shape:
[docs/CM4-BOARD.md](../../docs/CM4-BOARD.md).

- `cm4-board.pdf`: the drawing, six pages
- `cm4-board.kicad_pro`: open this in KiCad 7 or later
- `make_schematic.py`: made the drawing from lists of parts and nets, with
  KiCad 7's symbol libraries. Once the drawing is edited in KiCad, do not run
  it again: it overwrites the `.kicad_sch` files.
- `cm4-board.kicad_pcb`, `cm4-board-placement.pdf`: the board in real size, with all parts
  and tracks (the PDF shows the parts only)
- `make_board.py`: made the board and the paper template from one table of sizes and one of
  places. To correct a size, change it there. Do not run it again once parts are moved or tracks
  drawn in KiCad
- `make_tracks.py`, `tracks.txt`: the tracks. HDMI, USB, supply and planes are drawn by rule, the
  rest by the autorouter Freerouting and a finishing step. After a change of sizes or places run
  `make_board.py`, then `make_tracks.py rough` and `make_tracks.py more`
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
  under the module. Same parts and nets as the circuit. The HDMI pairs are in the same order
  at module, protection and socket
- the tracks: KiCad's rules show every line connected, no shorts, all distances kept (at least
  0.15 mm, holes 0.2 mm). What it still lists is harmless: outlines of the sockets beyond the
  edge, holes sized on purpose, R12 left empty, a few loose track ends
- the fast pairs are all on top, without a change of layer, over ground without gaps except at the
  sockets' own pins. HDMI: 34 to 37 mm, equal within 0.05 mm in a pair. USB: within 0.5 mm, the
  socket inside 3.7 mm, which USB 2 allows
- 5 V: calculated loss in the copper about 20 mV from the socket to the furthest user, at 3 A

That says the drawing is consistent. It does not say that the board works.

## Open

| What | Where |
|---|---|
| Keyboard ribbon: the order is known from the labels on the keyboard's board (5V, 5V, D-, D+, GND, GND). Photos show the contacts of the ribbon below, which suits the plug drawn. Measure before the first start. **The wrong way round it can destroy the keyboard** | J14, page 6 |
| Lights: order known (LED1, LED2, LED3, GND, supply; 1.25 mm). The plug drawn (Molex PicoBlade) agrees with photos in size and place. Open: the voltage of the supply, and whether a light comes on with a high or a low level | J5, page 3 |
| HOME button: goes to the keyboard's board, nothing needed here. Open: which key it sends | software |
| Size of the board: POWER IN to USB 4 measured on a real one, 100.8 mm as drawn. The rest (screws, depth, button) is from photos, 0.3 mm error expected | outline |
| Height of the button and sockets, length of the button's plunger, card holder | SW1, J9 to J13, J8 |
| USB-C socket: its legs come within 0.3 mm of the board's edge; ask the maker, or take a longer type | J1 |
| Height of the module above the board, and free space in the case | M1 |
| Pairs: 0.15 mm wide and 0.15 mm apart for USB (90 ohm), 0.12 and 0.18 for HDMI (98 ohm), own calculation for four layers with 0.1 mm between top and ground. To be checked with the layers of the maker | maker of the board |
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
