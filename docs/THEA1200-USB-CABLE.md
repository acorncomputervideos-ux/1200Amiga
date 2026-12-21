# THEA1200: does it answer over a USB cable?

The first step towards starting Pi4000 without a serial adapter. The H6 chip has
a loading mode in its ROM, called FEL: a PC can send it a program over USB. This
check only asks the chip its name. It writes nothing, starts nothing and reads no
memory.

**Nobody has tried this on a THEA1200 as far as we know.** The button and the
socket below are those of the THEA500 Mini, which has the same chip and a very
similar board ([guide](https://projectcarouselusb.eu/thea500-mini-fell-rescue-boot/)).

## You need

- a PC (Windows, Mac or Linux) with Python 3
- a USB cable with the large flat plug (**type A**) at **both** ends, for data. For a
  PC with only USB-C sockets: a USB-C to USB-A cable
- the THEA1200's normal power supply
- a screwdriver: the button is inside the case. Opening it may affect your warranty

Both ends of such a cable carry 5 V. Safest is one with the 5 V wire cut, or with a
"USB power blocker" that passes data. Without that, keep to the order below: it
connects the cable only while the THEA1200 is not running its own software.

## Prepare the PC

Get `tools/thea1200_fel_check.py` and install what it needs:

| | |
|---|---|
| Windows | `py -m pip install pyusb libusb-package` |
| Mac | `python3 -m venv fel` then `fel/bin/pip install pyusb libusb-package` |
| Debian, Ubuntu | `sudo apt install python3-usb` |

## The check

1. Unplug everything from the THEA1200, power too. Open the case. Touch bare metal
   first, and do not touch the board more than needed.
2. Look for a tiny push button on the main board. On the THEA500 Mini it is at the top
   right. In a photo of a THEA1200 board there is one next to the screw beside the white
   5-wire plug, on the edge away from the ports, labelled "uBOOT/..." (the rest is hard to
   read). **If you are not sure which one it is, stop and take a photo.** Never connect
   contacts with metal instead.
3. Connect HDMI and the power supply. Not the USB cable yet.
4. Hold the tiny button, switch on, count to three, let go.
   - The screen stays black: good, go on.
   - The usual picture appears: it was not the loading mode. Switch off, try again.
     Do not connect the cable.
5. Start the check on the PC:

   | | |
   |---|---|
   | Windows | `py thea1200_fel_check.py` |
   | Mac | `fel/bin/python thea1200_fel_check.py` |
   | Linux | `sudo python3 thea1200_fel_check.py` |

6. Connect the USB cable: one end to the PC, the other to the THEA1200's USB socket
   **next to HDMI**. The board labels it USB0, and USB 0 is the one the H6 uses for this mode.
7. Windows only, if it says there is no driver: start [Zadig](https://zadig.akeo.ie),
   menu Options, List All Devices, choose the one with USB ID `1F3A EFE8`,
   WinUSB, Install Driver. **Only that one** - your mouse or keyboard would stop
   working. Then start the check again.
8. Afterwards: unplug the USB cable, then switch off. The next start is a normal one.

`RESULT: OK` means that the cable, socket and button work.

## Nothing found

One change at a time, starting over at step 3 (cable unplugged):

1. Another cable: many are for charging only.
2. The THEA1200's other USB sockets.
3. Another socket on the PC, without a hub.
4. Hold the button longer, until the cable is connected.

## What to report

Everything the check printed, which socket it was, and where the button is - a photo
of the board helps most.
