# A board for the THEA1200 case with a Compute Module 4

Design brief. The idea: take out the THEA1200's main board and put in one of the
same shape, with a Raspberry Pi Compute Module 4 on it. Then Pi4000 starts from a
microSD card when the machine is switched on, and the original board stays
untouched in a drawer.

Status: an idea on paper, with a USB driver for it. No board has been built, and nothing has
run on a CM4 yet.

![The board with parts and tracks](images/cm4-board-placement.png)

## What is known, and from where

| | | Source |
|---|---|---|
| The keyboard speaks USB | connector labels 5V, D-, D+, GND; a trace pair to the USB hub chip; somebody has used it on a PC | photo of the board; [Oasis BBS](https://theoasisbbs.com/the-a1200-keyboard-doubles-as-a-usb-keyboard/) |
| Pi4000 starts on a CM4 | named in its source and `config.txt`, picture seen there by its authors; not tried here | source |
| **USB on a CM4 is new and untested on one** | the Pi 4 has an extra USB chip (VL805), a CM4 does not; see "The USB driver" | `machine/arm/cm4_usb.c` |
| The CM4 has one USB 2.0 port of its own | with `otg_mode=1` an xHCI controller drives it | [config.txt](https://www.raspberrypi.com/documentation/computers/config_txt.html), [CM4 datasheet](https://datasheets.raspberrypi.com/cm4/cm4-datasheet.pdf) |
| The CM4 fits | 55 x 40 mm; the wide part of the board is about 64.5 x 61.5 mm, with screws, the ports and the plug for the lights around it. Measure before relying on it | datasheet; photo |

## Parts of the board

| | Choice | Notes |
|---|---|---|
| Module | **CM4 Lite** (no eMMC), without wireless to begin with | Lite is needed for the microSD card. Wireless needs an area without copper under its antenna |
| Module connectors | 2 x Hirose DF40C-100DS-0.4V (1.5 mm) or DF40HC(3.0)-100DS-0.4V (3 mm) | the hardest parts to solder: let the board maker fit them |
| microSD | socket on the module's SD pins, at the front edge of the right part | `SD_PWR_ON` needs a pull-up, or it does not start from the card. Reachable without opening the case, if there is a place |
| HDMI | full size, from HDMI0 | pairs 100 ohm, matched to 0.15 mm within a pair; ESD protection |
| USB | module's port -> hub | pair 90 ohm; `USB_OTG_ID` to ground |
| Hub | a 7-port one (USB2517 or similar) for six: 4 sockets at the back, 1 inside, keyboard | a photo of a real THEA1200 shows four openings, USB 1 to USB 4. The CM4 IO Board's USB2514B has four ports: not enough here, as the keyboard needs one. Two of them in a row would also do |
| USB power | a current-limited switch per socket or pair | |
| Power in | USB-C, 5 V 3 A, a 5.1 kohm resistor from each CC pin to ground | the CM4 wants 4.75 - 5.25 V and takes about 1.4 A under load; the rest is for USB devices |
| Power button | a push button: once for on, two seconds for off ([manual](https://dl.retrogames.biz/manuals/thea1200/THEA1200%20User%20Manual%201.0.3.pdf)) | needs a push-button power chip (LTC2954 or similar) that switches the 5 V. Better if it tells Pi4000 first, so that a disk being written is finished |
| HOME button | nothing on this board | its two wires go to the keyboard's own board (CON3: Home, GND), seen in a photo. Which key it sends is not known yet; it could open the F11 menu |
| Lights | the 5-wire plug: LED1, LED2, LED3, GND and a supply (label hard to read) | straight from three GPIO pins through 470 ohm |
| Cooling | heatsink on the module; pads for a fan | |
| For testing | pads for serial (GPIO14, 15), `nRPIBOOT`, `RUN_PG`, `GLOBAL_EN` | |

Four copper layers, for the 90 and 100 ohm pairs. The starting point is Raspberry
Pi's own CM4 IO Board, whose KiCad files are published: module connectors, microSD,
HDMI and hub are all in there.

CM4 pins: 5 V 77, 79, 81, 83, 85, 87 - USB D- 103, D+ 105, `USB_OTG_ID` 101 -
HDMI0 TX2 170/172, TX1 176/178, TX0 182/184, clock 188/190, SDA 199, hotplug 153,
CEC 151 - SD clock 57, command 62, data 63, 67, 69, 61, `SD_PWR_ON` 75 -
`GPIO_VREF` 78 to 3.3 V (84, 86) - `RUN_PG` 92, `nRPIBOOT` 93, `GLOBAL_EN` 99.
Checked against the datasheet again for the circuit.

**The circuit is drawn: [hardware/cm4-board](../hardware/cm4-board/README.md)**, a first draft
as a KiCad project and [PDF](../hardware/cm4-board/cm4-board.pdf), with a list of what is still open.

The CM5 is for later: other pins in places, and Pi4000 for that chip knows the
Pi 500 only.

## The USB driver

Written, and tested in QEMU only (`scripts/test-cm4-usb-qemu.sh`), never on a CM4:

- If there is no USB chip on PCIe, the Pi 4 kernel uses the BCM2711's own controller
  (`machine/arm/cm4_usb.c`): keyboards, mice, joysticks, hubs, and plugging in and out.
  That is the THEA1200's USB code on another controller.
- The `[cm4]` part of `config.txt` switches the port on with `otg_mode=1`. Without it the
  log says so.
- No USB sticks and no USB sound there; floppies and hard disks are on the microSD card.

What QEMU cannot show: whether the real controller starts, its power, and slow keyboards
behind a fast hub like the USB2514B (QEMU's hub is slow itself). A CM4 IO Board has that
same path, module - USB2514B hub - sockets, and is the place to find out. The messages
are on the serial port, lines starting with `[XHCI]` and `[USB]`.

## Order of work

Each step answers a question before the next one costs money.

1. **Pi 4 in the case, no board.** A normal Pi 4 with a Pi4000 card. Tells whether you
   like the result. Its sockets do not line up; use short extension leads.
2. **Keyboard on a PC.** Find the four signals of the keyboard's six-way ribbon cable (unplugged
   from the main board), connect them to a USB cable. Check 5V and GND twice. Tells whether it is an ordinary USB keyboard, and which key sends what.
3. **CM4 Lite on a CM4 IO Board.** Does the USB driver work on the real thing?
4. **Measure** (below), draw the outline, print it on paper at 1:1, then in 3D with the
   ports, and try it in the case.
5. **Circuit** (draft 1 is there) **and board**, looked over by somebody who has made one with a CM4.
6. **Two to five boards**, fitted by the maker. Expect a second round.

## To measure

First, without opening anything: print [the template](images/cm4-board-template.pdf) at 100 % and
hold its strip against the back of the case. Or measure
from the middle of POWER IN to the middle of USB 4: it should be 100.8 mm.

With calipers, in mm. Take the board out; from its back left corner:

- outline: length, depth of both parts, thickness of the board
- centre and diameter of every screw hole
- centre of each port along the back edge, how far it stands out, and its height above
  the board; the openings in the case
- power button: centre, height
- height of the posts, and free space above and below the board
- keyboard ribbon: six contacts, 1.0 mm apart: 5V, 5V, D-, D+, GND, GND, printed on the keyboard's
  board (CON4). On the original main board 5V is towards the back. To find out: on which side
  of the ribbon the contacts are, at the main board's end
- light plug: 5 pins, 1.25 mm apart: LED1, LED2, LED3, GND, supply. To find out: the exact
  plug and the voltage

A flatbed scan of the bare board next to a ruler gives most of the positions at once.

### Measured so far

A photo of the open case shows the cable of the lights leaving the plug to the front, 47.5 mm from
the left end, and a thin wire, probably of the HOME button, that passes below the main board: no
parts on the underside.

In a photo of the underside, corrected with the board's own standard parts as rulers: the 0.800 mm
grid of the two memory chips and the 7.00 mm between the outer USB pins. Checked on parts not used
for that: USB-C legs 8.66 mm (standard 8.64), legs of the USB sockets 13.07 (13.14), button pins
4.51 (4.50), header pins 2.52 (2.54). Expect errors of about 0.3 mm. Good for a paper copy,
**not for ordering**. The first version of this table was wrong: 145 mm wide instead of 141.

Millimetres; x from the left end, y from the back edge, seen from above with the ports
towards you:

| | x | y |
|---|---|---|
| Whole board | 141.3 | 61.5 |
| Wide left part | 0 - 64.5 | to 61.5 |
| Right part | 64.5 - 141.3 | to 42.8 |
| Recess at the power button | 0 - 20.5 | 3.35 deep |
| Screws, hole about 2.5 | 2.55 / 6.65 / 60.55 / 68.3 / 121.2 | 5.4 / 58.5 / 58.4 / 17.1 / 17.2 |
| Plastic pins of the case, hole about 2.1 | 2.6 / 55.4 / 72.35 / 117.2 | 10.65 / 58.4 / 17.1 / 17.2 |
| Power button, USB-C, HDMI | 13.1 / 30.57 / 51.55 | back edge, ports stand out about 1.4 |
| USB sockets | 75.5 / 93.95 / 112.7 / 131.35 | back edge |
| USB socket inside | 99.05 | front edge of the right part |
| Keyboard plug | right edge | middle at 29.4 |
| Plug of the lights | middle at 47 (less exact) | front edge |

The board is drawn from this, with all parts and tracks (a draft, never built):
[cm4-board.kicad_pcb](../hardware/cm4-board/cm4-board.kicad_pcb),
[PDF](../hardware/cm4-board/cm4-board-placement.pdf) in real size.
