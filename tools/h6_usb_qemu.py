#!/usr/bin/env python3
"""The THEA1200 kernel's USB in QEMU (scripts/test-thea1200-usb-qemu.sh).

  h6_usb_qemu.py kernel initramfs output-folder case [stick.img]

Cases: ehci   USB 2 with companions: a full speed keyboard (OHCI), mouse and
              stick at high speed (EHCI)
       hub    everything behind two full speed hubs (OHCI)
       xhci   the USB 3 controller: stick, and keyboard and mouse behind a hub
       plug   nothing at the start; keyboard and mouse are plugged in later,
              the keyboard is pulled out and plugged in again
       plain  a stick without the folder "amiga": must stay untouched

SPDX-License-Identifier: MIT
"""
import hashlib, os, re, shutil, socket, subprocess, sys, tempfile, time

kernel, initramfs, out, case = sys.argv[1:5]
os.makedirs(out, exist_ok=True)
tmp = tempfile.mkdtemp()
stick = os.path.join(tmp, "stick.img")
if len(sys.argv) > 5: shutil.copyfile(sys.argv[5], stick)
EHCI = ["ich9-usb-ehci1,id=u"] + ["pci-ohci,masterbus=u.0,firstport=%d,num-ports=3" % n for n in (0, 3)]
STICK = "usb-storage,drive=s,id=st,bus=u.0"
devs = {"ehci":  EHCI + ["usb-kbd,id=k,bus=u.0,port=1,usb_version=1", "usb-mouse,id=m,bus=u.0,port=4", STICK + ",port=2"],
        # QEMU's hub is full speed: all of this is below OHCI
        "hub":   EHCI + ["usb-hub,bus=u.0,port=1", "usb-hub,bus=u.0,port=1.2", "usb-kbd,id=k,bus=u.0,port=1.1,usb_version=1",
                         "usb-mouse,id=m,bus=u.0,port=1.2.3,usb_version=1", STICK + ",port=1.3"],
        "xhci":  ["qemu-xhci,id=u", STICK + ",port=1", "usb-hub,bus=u.0,port=2", "usb-kbd,id=k,bus=u.0,port=2.1", "usb-mouse,id=m,bus=u.0,port=2.3"],
        "plug":  EHCI,
        "plain": EHCI + ["usb-kbd,id=k,bus=u.0,port=1", STICK + ",port=2"]}[case]
cmd = ["qemu-system-aarch64", "-M", "virt,gic-version=2,highmem=off", "-cpu", "cortex-a53", "-smp", "4", "-m", "512",
       "-device", "ramfb", "-display", "none", "-nic", "none", "-kernel", kernel,
       "-device", "loader,force-raw=on,addr=0x41000000,file=" + initramfs,
       "-serial", "file:%s/log" % tmp, "-monitor", "unix:%s/monitor,server,nowait" % tmp]
if case != "plug": cmd += ["-drive", "if=none,id=s,format=raw,file=" + stick]
for d in devs: cmd += ["-device", d]
before = hashlib.sha1(open(stick, "rb").read()).hexdigest() if case != "plug" else ""
qemu = subprocess.Popen(cmd, stderr=open(os.path.join(tmp, "err"), "w"))
log = lambda: open(tmp + "/log", "rb").read().decode("latin1") if os.path.exists(tmp + "/log") else ""
ok = True
def check(what, good):
    global ok
    ok &= bool(good); print(("ok    " if good else "FAIL  ") + case + ": " + what, flush=True)
def wait(rx, seconds, after=0):
    end = time.time() + seconds
    while time.time() < end and qemu.poll() is None:
        if re.search(rx, log()[after:]): return True
        time.sleep(.2)
    return False
try:
    for _ in range(100):
        mon = socket.socket(socket.AF_UNIX)
        try: mon.connect(tmp + "/monitor"); break
        except OSError: time.sleep(.05)
    def do(c): mon.sendall(c.encode() + b"\n"); time.sleep(.3)
    def pixels():
        f = tmp + "/s.ppm"
        if os.path.exists(f): os.unlink(f)
        do("screendump " + f)
        for _ in range(50):
            if os.path.exists(f) and os.path.getsize(f): break
            time.sleep(.1)
        time.sleep(.3)
        return open(f, "rb").read() if os.path.exists(f) else b""
    def key_works(name):
        time.sleep(2)
        a = pixels(); do("sendkey f11"); time.sleep(4); b = pixels()
        n = sum(a[i:i + 3] != b[i:i + 3] for i in range(15, len(a), 30)) * 30 / max(len(a), 1) if len(a) == len(b) else 0
        check("%s (%d %% of the picture changed)" % (name, n * 100), n > .05)
        do("sendkey esc"); time.sleep(3)
    check("the Amiga starts", wait("the Amiga runs", 40))
    if case == "plain":
        check("the stick is left alone", "it is left alone" in log())
        wait("Tastatur", 25); time.sleep(3)
        do("quit"); qemu.wait(10)
        check("not a byte changed on it", hashlib.sha1(open(stick, "rb").read()).hexdigest() == before)
    else:
        if case == "plug":
            check("no devices", "0 keyboard(s), 0 mouse/mice" in log())
            do("device_add usb-kbd,id=k,bus=u.0,port=1,usb_version=1"); check("keyboard plugged in", wait("USB\\]   keyboard", 8))
            do("device_add usb-mouse,id=m,bus=u.0,port=2"); check("mouse plugged in", wait("USB\\]   mouse", 8))
        else:
            check("keyboard, mouse and stick found", "1 keyboard(s), 1 mouse/mice, 0 joystick(s), a stick" in log())
            check("data partition on the stick", "BM-FAT] partition" in log() and "left alone" not in log())
            check("Kickstart from the stick", re.search(r"Kickstart test\.rom", log()))
        check("the keyboard is free", wait("bereit - Tastatur", 40))
        at = len(log())
        for _ in range(3): do("mouse_move 20 10")
        check("mouse reports", re.search("0627:0001 report, [3-9] bytes", log()[at:]))
        key_works("F11 on the USB keyboard opens the settings")
        if case == "plug":
            do("device_del k"); check("keyboard pulled out", wait("removed", 8))
            # QEMU 8.2 frees the keyboard once every processor has left its loop, and the
            # next device_add waits for that for good if one never does: this makes them
            do("stop"); do("cont")
            at = len(log())
            do("device_add usb-kbd,id=k,bus=u.0,port=1,usb_version=1"); check("and plugged in again", wait("USB\\]   keyboard", 8, at))
            key_works("F11 again")
        else:
            do("quit"); qemu.wait(10)
            check("written to the stick", hashlib.sha1(open(stick, "rb").read()).hexdigest() != before)
            part = os.path.join(tmp, "part.img")
            d = open(stick, "rb").read()
            lba = int.from_bytes(d[446 + 8:446 + 12], "little")
            open(part, "wb").write(d[lba * 512:])
            r = subprocess.run(["fsck.fat", "-n", part], capture_output=True, text=True)
            check("its file system is in order", r.returncode == 0)
            if r.returncode: print(r.stdout)
    check("no exception", not re.search("EXCEPTION|does not start|out of memory", log()))
finally:
    if qemu.poll() is None: qemu.kill()
    qemu.wait()
    shutil.copyfile(tmp + "/log", os.path.join(out, "thea1200-usb-%s.log" % case))
    print("".join(l for l in open(tmp + "/err") if "vgabios" not in l), end="")
    shutil.rmtree(tmp)
sys.exit(not ok)
