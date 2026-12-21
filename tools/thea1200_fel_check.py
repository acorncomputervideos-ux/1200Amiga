#!/usr/bin/env python3
"""Does the THEA1200 answer over a USB cable? (docs/THEA1200-USB-CABLE.md)

  python3 thea1200_fel_check.py [minutes to wait, default 5]

Waits for an Allwinner chip in FEL mode, the loading mode in its ROM, and asks
which chip it is. That is all: this program has no code to write to the machine,
to start anything on it or to read its memory.

Needs Python 3.7 and:  python3 -m pip install pyusb libusb-package
(Debian, Ubuntu: sudo apt install python3-usb)

The request is the first one of "sunxi-fel version" (sunxi-tools), byte for byte.
On an H6 that program goes on to write and run a few bytes; this one stops there.

SPDX-License-Identifier: MIT
"""
import platform, struct, sys, time

ALLWINNER, FEL = 0x1f3a, 0xefe8
CHIPS = {0x1728: "H6"}


class NoAnswer(Exception):
    pass


def transfer(send, recv, read, data):
    """One packet with its envelope. read: data is the length to get."""
    n = data if read else len(data)
    send(struct.pack("<8sIIHI10x", b"AWUC", n, 0x0c000000, 0x11 if read else 0x12, n))
    got = recv(n) if read else send(data)
    end = recv(13)
    if len(end) != 13 or end[:4] != b"AWUS":
        raise NoAnswer("unexpected end of a transfer: " + end.hex())
    return got


def version(send, recv):
    """The 32 bytes a chip in FEL mode says about itself."""
    transfer(send, recv, False, struct.pack("<IIII", 1, 0, 0, 0))
    v = transfer(send, recv, True, 32)
    transfer(send, recv, True, 8)
    if len(v) != 32 or v[:8] != b"AWUSBFEX":
        raise NoAnswer("not a FEL answer: " + v.hex())
    return v


def chip(v):
    return struct.unpack_from("<I", v, 8)[0] >> 8 & 0xffff


def ask(dev):
    import usb.util
    try:
        if platform.system() == "Linux" and dev.is_kernel_driver_active(0):
            dev.detach_kernel_driver(0)
    except NotImplementedError:
        pass
    itf = dev.get_active_configuration()[(0, 0)]
    usb.util.claim_interface(dev, itf)
    try:
        def end(way):
            return usb.util.find_descriptor(itf, custom_match=lambda e:
                usb.util.endpoint_direction(e.bEndpointAddress) == way and usb.util.endpoint_type(e.bmAttributes) == usb.util.ENDPOINT_TYPE_BULK)
        out, into = end(usb.util.ENDPOINT_OUT), end(usb.util.ENDPOINT_IN)
        if out is None or into is None:
            raise NoAnswer("no bulk endpoints")

        def send(data):
            if out.write(data, 5000) != len(data):
                raise NoAnswer("only a part was sent")

        def recv(n):
            got = b""
            while len(got) < n:
                part = bytes(into.read(n - len(got), 5000))
                if not part:
                    raise NoAnswer("an empty answer")
                got += part
            return got
        return version(send, recv)
    finally:
        usb.util.dispose_resources(dev)


DRIVER = {
    "Windows": "Windows has no driver for it yet. Leave the THEA1200 as it is, start Zadig\n"
               "(https://zadig.akeo.ie), choose the device with USB ID 1F3A EFE8 - no other! -\n"
               "and WinUSB, press Install Driver. Then start this check again.",
    "Linux": "No permission, most likely. Start this check again with sudo in front."}


def main():
    try:
        import usb.core
    except ImportError:
        print("The Python module pyusb is missing. Install it with\n  python3 -m pip install pyusb libusb-package\n"
              "or on Debian and Ubuntu:  sudo apt install python3-usb")
        return 2
    try:
        import libusb_package
        backend = libusb_package.get_libusb1_backend()
    except ImportError:
        backend = None
    try:
        minutes = float(sys.argv[1]) if len(sys.argv) > 1 else 5
    except ValueError:
        print(__doc__)
        return 2
    print("Waiting for the THEA1200 in FEL mode, up to %g minutes. Ctrl+C stops." % minutes, flush=True)
    end, dev = time.time() + minutes * 60, None
    while dev is None:
        try:
            dev = usb.core.find(idVendor=ALLWINNER, idProduct=FEL, backend=backend)
        except usb.core.NoBackendError:
            print("libusb is missing:  python3 -m pip install libusb-package")
            return 2
        if dev is None:
            if time.time() > end:
                print("\nRESULT: nothing found.\nThe PC saw no chip in FEL mode. This says nothing bad about the THEA1200.\n"
                      "Next: the list \"Nothing found\" in docs/THEA1200-USB-CABLE.md.")
                return 1
            time.sleep(.3)
    print("Found a device with the right USB ID (1f3a:efe8). Asking which chip it is ...", flush=True)
    time.sleep(.5)
    try:
        v = ask(dev)
    except NoAnswer as e:
        print("\nRESULT: found, but the answer is odd: %s" % e)
        return 1
    except (usb.core.USBError, NotImplementedError) as e:
        print("\nRESULT: found, but it could not be asked: %s" % e)
        print(DRIVER.get(platform.system(), "Unplug, start over with the button, and try once more."))
        print("If that was done already: switch the THEA1200 off, start over with the button.")
        return 1
    name = CHIPS.get(chip(v))
    print("Chip: %04x%s\nAnswer: %s" % (chip(v), " (Allwinner %s)" % name if name else "", v.hex()))
    if not name:
        print("\nRESULT: a chip in FEL mode, but not the H6 of a THEA1200. Is another device connected?")
        return 1
    print("\nRESULT: OK - the cable and the button work.\n"
          "Nothing was changed. Switch the THEA1200 off, unplug the cable, and it starts as always.")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        print("\nStopped.")
        sys.exit(1)
