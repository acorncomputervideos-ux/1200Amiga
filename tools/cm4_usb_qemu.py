#!/usr/bin/env python3
"""Pi4000: runs the Compute Module 4's USB driver in QEMU, presses keys, moves
the mouse, pulls plugs. Called by scripts/test-cm4-usb-qemu.sh."""
import json, os, re, socket, subprocess, sys, tempfile, time

on, off, out = sys.argv[1:4]
tmp = tempfile.mkdtemp()
bad = 0
def check(what, ok):
    global bad
    print('  ok    ' if ok else '  FAILED', what, flush=True); bad += not ok

class Machine:
    def __init__(self, image, name, *devices):
        self.log = os.path.join(out, f'cm4-usb-{name}-log.txt')
        if os.path.exists(self.log): os.unlink(self.log)
        path = f'{tmp}/{name}'
        cmd = ['qemu-system-aarch64', '-M', 'virt,highmem=off', '-cpu', 'cortex-a72', '-m', '256', '-display', 'none', '-nic', 'none',
               '-kernel', image, '-serial', f'file:{self.log}', '-qmp', f'unix:{path},server=on,wait=off', '-device', 'qemu-xhci,id=a']
        for d in devices: cmd += ['-device', d]
        self.q = subprocess.Popen(cmd)
        while not os.path.exists(path):
            if self.q.poll() is not None: sys.exit('QEMU does not start')
            time.sleep(.05)
        s = socket.socket(socket.AF_UNIX); s.connect(path); self.f = s.makefile('rw')
        self.f.readline(); self.qmp('qmp_capabilities')
    def qmp(self, cmd, **a):
        self.f.write(json.dumps({'execute': cmd, 'arguments': a}) + '\n'); self.f.flush()
        while True:
            r = json.loads(self.f.readline())
            if 'error' in r: print('  QEMU:', cmd, r['error']['desc'])
            if 'return' in r or 'error' in r: return r
    def text(self): return open(self.log, errors='replace').read() if os.path.exists(self.log) else ''
    def wait(self, pattern, seconds=15, after=0):
        end = time.time() + seconds
        while time.time() < end:
            if re.search(pattern, self.text()[after:]): return True
            time.sleep(.05)
        return False
    def key(self, c, down): self.qmp('input-send-event', events=[{'type': 'key', 'data': {'down': down, 'key': {'type': 'qcode', 'data': c}}}])
    def move(self, x, y): self.qmp('input-send-event', events=[{'type': 'rel', 'data': {'axis': 'x', 'value': x}}, {'type': 'rel', 'data': {'axis': 'y', 'value': y}}])
    def stop(self): self.q.kill(); self.q.wait()

m = Machine(on, 'on', 'usb-hub,bus=a.0,port=1', 'usb-hub,bus=a.0,port=1.4', 'usb-kbd,id=k,bus=a.0,port=1.1', 'usb-mouse,id=m,bus=a.0,port=1.4.2')
try:
    check('nothing on PCIe, so the chip\'s own USB, with its power on', m.wait(r'MAILBOX tag 28001, 3 3'))
    check('keyboard behind the hub, mouse behind a second one', m.wait(r'ready: 1 keyboard\(s\), 1 mouse'))
    n = len(m.text())
    for i in range(40): m.key('a', True); time.sleep(.04); m.key('a', False); time.sleep(.04); m.move(5, 2); time.sleep(.02)
    time.sleep(.5)
    t = m.text()[n:]
    check('40 times the A key, pressed and released', t.count('RAW 20') == 40 and t.count('RAW a0') == 40)
    check('40 mouse movements', t.count('MOUSE 5 2 0') == 40)
    for i in range(3):
        n = len(m.text())
        m.key('b', True); m.wait('RAW 35', 3, n)
        m.qmp('device_del', id='k' if not i else f'k{i}')
        check(f'keyboard pulled out ({i + 1}): its key is let go', m.wait('RAW b5', 5, n) and m.wait('removed', 5, n))
        n = len(m.text())
        m.qmp('device_add', driver='usb-kbd', bus='a.0', port=f'1.{i + 2 if i < 2 else 1}', id=f'k{i + 1}')
        found = m.wait('keyboard', 8, n); time.sleep(.3)
        m.key('c', True); time.sleep(.1); m.key('c', False)
        check('... plugged in elsewhere, it types', found and m.wait('RAW 33[\\s\\S]*RAW b3', 5, n))
    n = len(m.text()); m.move(9, 9)
    check('the mouse still moves', m.wait('MOUSE 9 9 0', 5, n))
finally: m.stop()

m = Machine(off, 'off', 'usb-kbd,bus=a.0')
try:
    check('without otg_mode=1: says so and leaves the controller alone', m.wait('otg_mode=1') and m.wait(r'no USB\n') and 'MAILBOX' not in m.text())
finally: m.stop()
print('FAILED' if bad else 'PASSED')
sys.exit(bad != 0)
