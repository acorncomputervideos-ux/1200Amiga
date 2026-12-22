# Tang Nano 20K board for the THEA1200 case: circuit and board

A board in the shape of the THEA1200's main board, that carries two bought modules on
sockets: a Sipeed Tang Nano 20K, which becomes an Amiga with
[NanoMig](https://github.com/MiSTle-Dev/NanoMig), and a Raspberry Pi Pico H for keyboard,
mouse and joysticks. It is the other way to do what [cm4-board](../cm4-board/README.md) does
with a Compute Module 4; Pi4000 does not run on it.

**Draft 1: circuit, places and tracks. Never built, not reviewed. Not for ordering.**

![The board with parts and tracks](../../docs/images/tang-board-placement.png)

- `tang-board.pdf`: the circuit, six pages; `tang-board-placement.pdf`: the board in real size
- `tang-board.kicad_pro`: open this in KiCad 7 or later
- `make_schematic.py`, `make_module_footprint.py`, `make_board.py`: made them, from lists of
  parts, nets, sizes and places. Do not run them again once something is changed in KiCad
- `make_tracks.py`, `tracks.txt`: the tracks. HDMI, USB, supply and planes are drawn by rule. The rest
  came from the autorouter Freerouting, and around the hub from cm4-board, which is the same there.
  `make_tracks.py keep` draws the rules again and keeps the rest
- `parts-list.csv`: the parts, with those still open. `REVIEW.md`: what a reviewer should look at

## How it works

| | |
|---|---|
| Amiga | Tang Nano 20K with pins, on two 20-pin sockets. The disks are on a microSD card in its own slot, on its underside: lift it out to change the card |
| Picture | the Tang Nano gives HDMI only at its own socket. A plug with a flat ribbon (20 wires, 0.5 mm) brings it to J6, and tracks to the TV socket at the back |
| USB | Pico GP2 (D+), GP3 (D-) to the hub; or, if its program uses the Pico's own USB socket, a cable from there to the 4-pin plug J3: four sockets at the back, one inside, the keyboard. At 12 Mbit/s, enough for keyboard, mouse and joysticks |
| Between the two | Tang 42, 41, 56, 54, 51 to Pico GP16 (MISO), 19 (MOSI), 17 (CS), 18 (clock), 22 (interrupt) |
| 5 V | USB-C at the back, ON/OFF button. U5 and U19 let it into the modules but not back |
| Lights | one always on; two follow pins 15 and 16 of the Tang Nano. Two push-on jumpers suit the board to them: J15 (LIGHTS) chooses 3.3 V or 5 V, J16 (INVERT) whether they light at a low or a high level |

Shape, screws, sockets at the back, hub, power switch: the same as cm4-board, with the same
open questions about sizes.

## What NanoMig can do

Known from its web pages and forum as found by a search, not tried here. Its older texts say
no AGA on this module; the page of the beta release 0.11 lists A1200, AGA and 68020 for the
Tang Nano 20K. The module has 8 MB in all: 2 MB chip and 4 to 5.5 MB fast memory. Reports: some
games need more, crashes with 5.5 MB, and slower than a fast emulator. Kickstart files are not part of it
or of this repository.

## Checked

- KiCad 9's electrical rules check: no errors, no warnings
- all 541 pins of the 107 parts are on the net they were meant for
- the pins of the Tang Nano that are used: the same in two of Sipeed's pictures, from above and below
- tracks: KiCad's rules show every line connected, no shorts, all distances kept (at least 0.15 mm,
  holes 0.2 mm). What it still lists is harmless: outlines of the sockets beyond the edge, holes sized
  on purpose, one via that leads nowhere, and two places where parts are closer than recommended
- HDMI: 25 to 30 mm, equal within 0.1 mm in a pair. The ribbon turns back on itself, so its wires arrive
  in the opposite order; the four pairs cross at the bottom of the board, over ground of their own
- USB: pairs equal within 0.5 mm, the socket inside 3.7 mm, which USB 2 allows
- 5 V: calculated loss in the copper about 20 mV from the socket to the furthest user
- on a real THEA1200, with a ruler: middle of POWER IN to middle of USB 4 is 100.8 mm, as drawn
- no part is on top of another. Closer than recommended, but not touching: the plug of the
  lights and the front socket of the Pico; the plug of the keyboard and U2

## Open

| What | Where |
|---|---|
| **Ribbon for HDMI: makers order the wires differently.** Drawn for a plug with the wires in HDMI order, HDMI pin 1 at contact 20 of J6. A user of Adafruit's forum gives another order for their kit (contacts 1 to 3: 5 V, 4 hot plug, 5 SDA, 6 SCL, 7 CEC, 8 GND, then for clock, D0, D1, D2 each time shield, -, +; seen only as quoted by a search, not confirmed), so that kit would not work with the board as drawn. Measure the bought plug, then correct J6 and the tracks; or use an ordinary short HDMI cable and an HDMI socket in place of J6 | J6, page 4 |
| Pico: does its program use GP2 and GP3 for USB, or its own socket? The board can do both: with its own socket, a cable from micro-USB to a 4-pin plug goes to J3 | M2, page 3 |
| Height: the modules with the HDMI plug need about 22 mm above the board (estimate); pictures suggest 27 mm or more, and the owner of the machine reports that the modules fit (no figure noted) | M1, M2 |
| Rows of the Tang Nano (20.32 mm apart) measured in a picture, to be checked on a real one | M1 |
| Lights: plug (Molex PicoBlade, 5 x 1.25 mm) and order (LED1, LED2, LED3, GND, supply) agree with photos and a teardown video. Open: 3.3 V or 5 V, and low or high level. **The board can do all four**: start with J15 at 3V3 and J16 empty; if the lights do the opposite of what they should, put a jumper on J16; only if they stay dark both ways, try 5V | J5, J15, J16 |
| LM66100: pins 1 to 5 agree with TI's datasheet, pin 6 (output) with a pin list of others, all as quoted by a search: look at the datasheet once more | U5, U19 |
| Do Tang pins 15 and 16 show anything useful with NanoMig | page 3 |
| Keyboard ribbon: photos show its contacts below (blue strip on top at both ends), so TE 84952-6. The order (5V, 5V, D-, D+, GND, GND) is from the labels on the keyboard's board and agrees with how the ribbon runs: still measure before the first start, **the wrong way round it can destroy the keyboard** | J14 |
| Pairs: widths calculated for four layers with 0.1 mm between the outer and the next layer; to be checked with the maker's layers | maker of the board |
| Review by somebody who has made such boards | all |
