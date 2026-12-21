#!/usr/bin/env python3
"""Runs the THEA1200 kernel's QEMU variant (scripts/test-thea1200-qemu.sh).

  h6_qemu.py kernel initramfs disk.img output-folder [seconds [regex]]

seconds: at most until the regex (the ROM is up; default: AROS's graphics driver)
appears in the log.

Watches the serial log, saves the picture (thea1200-qemu.png), opens the
settings with F11 typed on the serial console (thea1200-qemu-menu.png).

SPDX-License-Identifier: MIT
"""
import os, re, socket, struct, subprocess, sys, tempfile, time, zlib

kernel, initramfs, disk, out = sys.argv[1:5]
limit = float(sys.argv[5]) if len(sys.argv) > 5 else 100
ready = (sys.argv[6] if len(sys.argv) > 6 else r"SetSwitch 1").encode()
os.makedirs(out, exist_ok=True)
tmp = tempfile.mkdtemp()
log = b""

def connect(path):
    for _ in range(100):
        s = socket.socket(socket.AF_UNIX)
        try: s.connect(path); return s
        except OSError: s.close(); time.sleep(.05)
    sys.exit("ERROR: QEMU does not answer")

def read(seconds, until=None):
    global log
    end = time.time() + seconds
    while time.time() < end and not (until and re.search(until, log)):
        try:
            got = serial.recv(65536)
            if not got: return
            log += got
        except socket.timeout: pass

def picture(name):
    """-> width, height, the set of colours, the raw pixels"""
    ppm = os.path.join(tmp, "s.ppm")
    if os.path.exists(ppm): os.unlink(ppm)
    monitor.sendall(b"screendump %s\n" % ppm.encode())
    for _ in range(50):
        read(.1)
        if os.path.exists(ppm) and os.path.getsize(ppm) > 100: break
    read(.3)
    data = open(ppm, "rb").read()
    w, h = map(int, data.split(b"\n", 3)[1].split())
    pix = data.split(b"\n", 3)[3]
    chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    rows = b"".join(b"\0" + pix[y * w * 3:(y + 1) * w * 3] for y in range(h))
    with open(os.path.join(out, name), "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))
    return w, h, {pix[i:i + 3] for i in range(0, len(pix), 3)}, pix

qemu = subprocess.Popen(["qemu-system-aarch64", "-M", "virt,gic-version=2,highmem=off", "-cpu", "cortex-a53", "-smp", "4", "-m", "512",
    "-device", "ramfb", "-display", "none", "-nic", "none", "-kernel", kernel,
    "-device", "loader,force-raw=on,addr=0x41000000,file=" + initramfs,
    "-device", "loader,force-raw=on,addr=0x50000000,file=" + disk,
    "-serial", "unix:%s/serial,server" % tmp, "-monitor", "unix:%s/monitor,server,nowait" % tmp])
ok = True
def check(what, good):
    global ok
    ok &= bool(good)
    print(("ok    " if good else "FAIL  ") + what)
try:
    serial = connect(tmp + "/serial"); serial.settimeout(.1)
    monitor = connect(tmp + "/monitor")
    start = time.time()
    read(limit, rb"the Amiga runs")
    check("the kernel starts the Amiga", b"the Amiga runs" in log)
    check("disk image in memory mounted", re.search(rb"disk image in memory: \d+ MB", log))
    read(start + limit - time.time(), ready)
    check("the ROM is up after %d s" % (time.time() - start), re.search(ready, log))
    read(12)                                                    # the start picture goes
    w, h, colours, before = picture("thea1200-qemu.png")
    check("picture %dx%d, %d colours" % (w, h, len(colours)), len(colours) >= 4)
    serial.sendall(b"\x1b[23~")                                 # F11
    read(4)
    w, h, colours, after = picture("thea1200-qemu-menu.png")
    changed = sum(before[i:i + 3] != after[i:i + 3] for i in range(0, len(after), 3)) * 3 / len(after)
    check("F11 opens the settings (%d %% of the picture changed)" % (changed * 100), changed > .05)
    check("no exception", not re.search(rb"EXCEPTION|does not start", log))
finally:
    qemu.kill(); qemu.wait()
    open(os.path.join(out, "thea1200-qemu.log"), "wb").write(log)
print("PASSED" if ok else "FAILED")
sys.exit(not ok)
