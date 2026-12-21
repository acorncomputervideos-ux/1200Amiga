#!/usr/bin/env python3
"""tools/thea1200_fel_check.py against a simulated chip. The second half needs pyusb.
SPDX-License-Identifier: MIT"""
import contextlib, io, os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
sys.dont_write_bytecode = True
import thea1200_fel_check as fel

# what sunxi-fel 1.4.2 sends for the version, recorded; "<" is what it reads
WANT = ["4157554300000000100000000000000c12001000000000000000000000000000", "01000000000000000000000000000000", "<13",
        "4157554300000000200000000000000c11002000000000000000000000000000", "<32", "<13",
        "4157554300000000080000000000000c11000800000000000000000000000000", "<8", "<13"]
H6 = b"AWUSBFEX" + bytes.fromhex("002817000100000001004408007e0000") + bytes(8)
bad = 0


def check(what, good):
    global bad
    if not good:
        print("FAILED: " + what); bad = 1


class Chip:
    def __init__(self, answer=H6): self.log, self.answer = [], answer
    def send(self, d): self.log.append(bytes(d).hex())
    def recv(self, n):
        self.log.append("<%d" % n)
        return {13: b"AWUS" + bytes(9), 32: self.answer}.get(n, bytes(n))


c = Chip()
check("answer", fel.chip(fel.version(c.send, c.recv)) == 0x1728)
check("the bytes of sunxi-fel, and none after them", c.log == WANT)
try:
    c = Chip(bytes(32)); fel.version(c.send, c.recv); check("a wrong answer is noticed", False)
except fel.NoAnswer:
    pass

try:
    import usb.backend, usb.core
    from types import SimpleNamespace as NS
except ImportError:
    print("pyusb is not installed: the USB part is not tested")
    print("FAILED" if bad else "ok"); sys.exit(bad)


class Backend(usb.backend.IBackend):
    """an H6 at the level of libusb"""
    def __init__(self, chip, present=True, error=None): self.chip, self.present, self.error = chip, present, error
    def enumerate_devices(self): return [1] if self.present else []
    def get_device_descriptor(self, d):
        return NS(bLength=18, bDescriptorType=1, bcdUSB=0x200, bDeviceClass=0, bDeviceSubClass=0, bDeviceProtocol=0, bMaxPacketSize0=64,
                  idVendor=0x1f3a, idProduct=0xefe8, bcdDevice=0x2b3, iManufacturer=0, iProduct=0, iSerialNumber=0, bNumConfigurations=1,
                  address=2, bus=1, port_number=1, port_numbers=(1,), speed=3)
    def get_configuration_descriptor(self, d, c):
        return NS(bLength=9, bDescriptorType=2, wTotalLength=32, bNumInterfaces=1, bConfigurationValue=1, iConfiguration=0, bmAttributes=0x80, bMaxPower=75, extra_descriptors=[])
    def get_interface_descriptor(self, d, i, a, c):
        if i or a: raise IndexError
        return NS(bLength=9, bDescriptorType=4, bInterfaceNumber=0, bAlternateSetting=0, bNumEndpoints=2, bInterfaceClass=255, bInterfaceSubClass=255,
                  bInterfaceProtocol=255, iInterface=0, extra_descriptors=[])
    def get_endpoint_descriptor(self, d, e, i, a, c):
        return NS(bLength=7, bDescriptorType=5, bEndpointAddress=(0x82, 1)[e], bmAttributes=2, wMaxPacketSize=512, bInterval=0, bRefresh=0, bSynchAddress=0, extra_descriptors=[])
    def open_device(self, d):
        if self.error: raise self.error
        return 1
    def close_device(self, h): pass
    def get_configuration(self, h): return 1
    def claim_interface(self, h, i): pass
    def release_interface(self, h, i): pass
    def is_kernel_driver_active(self, h, i): return False
    def bulk_write(self, h, ep, i, data, t): check("endpoint out", ep == 1); self.chip.send(data.tobytes()); return len(data)
    def bulk_read(self, h, ep, i, buff, t):
        check("endpoint in", ep == 0x82)
        d = self.chip.recv(len(buff)); buff[:len(d)] = type(buff)("B", d); return len(d)


def run(backend):
    real, out = usb.core.find, io.StringIO()
    usb.core.find = lambda **k: real(**{**k, "backend": backend})
    sys.argv = ["check", "0.01"]
    try:
        with contextlib.redirect_stdout(out): rc = fel.main()
    finally:
        usb.core.find = real
    return rc, out.getvalue()


c = Chip()
rc, text = run(Backend(c))
check("whole program: H6\n" + text, rc == 0 and "RESULT: OK" in text and c.log == WANT)
rc, text = run(Backend(Chip(H6[:8] + bytes.fromhex("00231800") + H6[12:])))
check("another chip\n" + text, rc == 1 and "not the H6" in text)
rc, text = run(Backend(Chip(bytes(32))))
check("odd answer\n" + text, rc == 1 and "odd" in text)
rc, text = run(Backend(Chip(), present=False))
check("nothing there\n" + text, rc == 1 and "nothing found" in text)
for e in (usb.core.USBError("Access denied", -3, 13), NotImplementedError("Operation not supported or unimplemented on this platform")):
    rc, text = run(Backend(Chip(), error=e))
    check("may not open it\n" + text, rc == 1 and "could not be asked" in text)
print("FAILED" if bad else "ok")
sys.exit(bad)
