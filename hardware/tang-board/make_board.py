#!/usr/bin/env python3
"""Draws the board: its shape, the ports, and a place for every part.

  make_board.py [folder with KiCad's footprints]

Writes tang-board.kicad_pcb and the paper template in docs/images. All sizes are
in the table below; to correct one, change it and run this again (needs kicad-cli).
The tracks come from tracks.txt, made by make_tracks.py.
Once parts are moved or tracks drawn in KiCad, do not run it again: it overwrites the board.

SPDX-License-Identifier: MIT
"""
import math, os, re, subprocess, sys, tempfile, uuid

HERE = os.path.dirname(os.path.abspath(__file__))
FP = sys.argv[1] if len(sys.argv) > 1 else '/usr/share/kicad/footprints'

# ---- sizes in mm. x from the left end, d from the back edge, seen from above with
# the ports towards you. Measured in a photo, with the original's own parts as
# rulers (USB pins 7.00, memory chips 0.800): expect 0.3 mm error, more at the button.
WIDTH, DEPTH_L, DEPTH_R = 141.3, 61.5, 42.8     # whole width; depth of the left and of the right part
LEFT = 64.5                                     # width of the deep left part
RECESS, RECESS_D = 20.5, 3.35                   # step in the back edge at the button
SCREWS = [(2.55, 5.4), (6.65, 58.5), (60.55, 58.4), (68.3, 17.1), (121.2, 17.2)]
PINS = [(2.6, 10.65), (55.4, 58.4), (72.35, 17.1), (117.2, 17.2)]   # plastic pins of the case go through these
SCREW_HOLE, PIN_HOLE = 2.7, 2.4                 # original about 2.5 and 2.1
BUTTON, USBC, HDMI = 13.1, 30.57, 51.55         # centres
USB = [75.5, 93.95, 112.7, 131.35]
USB_IN = 99.05                                  # the one inside, facing the front
FACE = 1.4                                      # how far the ports stick out at the back
TANG = (30.12, 39.2)                            # middle of the Tang Nano, from the left and FRONT edge; its HDMI end to the right
PICO = (33.0, 17.15)                            # middle of the Pico; its USB end to the right
KEYBOARD_D, LIGHTS = 29.4, 47.0                 # middle of the plugs: at the right edge, at the front edge
# The small parts: x from the left end, y from the FRONT edge, turn in degrees.
SMALL = """
# 5 V in, switch and button chip, between the button and HDMI
D1 31.5 52.3 0    C1 26.45 51.7 0   Q1 21.9 53.0 180  U1 23.2 57.8 0    C4 19.9 56.6 90   R5 23.2 60.4 0
R3 18.6 46.9 0    R4 20.9 46.9 0    C2 23.2 46.9 0    C3 25.5 46.9 0
C5 39.2 52.0 0    C6 39.2 54.4 0    C7 42.05 51.75 90   R1 37.0 57.0 90   R2 38.2 57.0 90
# HDMI: protection between ribbon and socket
U3 60.4 48.4 270  U4 57.3 48.4 270
# lights
R9 39.5 3 90      R10 38.4 3 90     R11 37.3 3 90
U20 40.0 14.0 0    C48 45.0 12.0 0   R12 40.0 17.9 0   F1 72.6 27.6 90
# 5 V of the modules, under them; hub line of the Pico
U5 9.5 33.0 0     C15 13.0 33.0 90  C16 7.0 33.0 90    U19 50.0 21.6 0   C10 53.4 21.6 90   C11 47.4 21.6 90
R13 60.2 18.4 0   R14 60.2 17.2 0
# start of the hub
R7 107.6 20.6 0   C17 107.6 21.8 0
# hub: supply capacitors at their pins, between the pairs
U6 120.5 31.5 90  C18 118.75 37.95 270  C19 121.25 37.95 270
C20 127.05 32.0 0  C26 127.05 31.0 0  C22 113.9 29.15 180 C23 113.9 31.4 180 C27 114.0 34.35 180 R17 114.0 35.4 180 C24 114.0 36.45 180
C21 117.3 23.6 270 R16 111.4 31.3 0 Y1 110.6 35.1 180 C28 111.9 37.8 180 C29 109.7 37.8 180 R18 111.3 39.0 180 C25 111 25 0
RN1 115.0 24.3 270 RN2 119.55 24.3 270 RN3 124.0 24.3 270 RN4 127 35.3 180
# 3.3 V for the hub, fan, test points
U2 130.5 23 0     C8 137.2 20.4 0   C9 137.2 22.8 0   J4 110.5 21 90    TP1 117 20.6 0    TP2 120 20.6 0  TP3 123 20.6 0
# every USB socket: switch, protection (the lines run through it), capacitors
U13 75.85 44.95 90 U7 81.0 45.1 0    C31 84.7 44.6 90  C30 81 42.8 0     C32 78.25 45.0 90
U14 93.95 44.95 90 U8 99.0 45.1 0   C34 102.3 44.6 90   C33 99.0 42.8 0   C35 96.25 45.0 90
U15 112.7 44.95 90 U9 108.0 45.1 0  C37 104.7 44.6 90 C36 108.0 42.8 0  C38 115.0 45.0 90
U16 131.35 44.95 90 U10 136.3 45.1 0 C40 139.6 44.6 90 C39 136.3 42.8 0 C41 133.6 45.0 90
U17 103.2 36.6 0  U11 95.2 36.8 180 C43 90.7 36.9 90  C42 92.6 36.8 90  C44 86.6 38.2 0
U18 131.6 32.1 180 U12 131.6 36.4 0 C46 131.3 39.35 0    C45 128.4 28.7 90  C47 131.6 29.6 0
"""
# --------------------------------------------------------------------------------

Y = lambda d: round(DEPTH_L - d, 3)             # in the file y runs from the front edge to the back
OX, OY = 60, 60                                 # place on the page
uid = lambda *a: str(uuid.uuid5(uuid.UUID('6f1d3c52-0000-4000-8000-000000001221'), '/'.join(map(str, a))))
out = []

def outline():
    """corners with their radius; the two inside ones are what a router bit can do"""
    s, r = Y(DEPTH_R), Y(RECESS_D)
    return [(0, 0, .5), (LEFT, 0, .5), (LEFT, s, 1), (WIDTH, s, .5), (WIDTH, DEPTH_L, .5), (RECESS, DEPTH_L, .5), (RECESS, r, 1), (0, r, .5)]
def edges():
    P = outline(); n = len(P); unit = lambda a, b: ((b[0] > a[0]) - (b[0] < a[0]), (b[1] > a[1]) - (b[1] < a[1]))
    ends = []
    for i, (x, y, r) in enumerate(P):
        u, v = unit(P[i], P[i - 1]), unit(P[i], P[(i + 1) % n])
        a, b = (x + u[0] * r, y + u[1] * r), (x + v[0] * r, y + v[1] * r); c = (x + (u[0] + v[0]) * r, y + (u[1] + v[1]) * r); k = 2 ** -.5
        ends.append((a, (c[0] - (u[0] + v[0]) * r * k, c[1] - (u[1] + v[1]) * r * k), b))
    for i in range(n): yield 'arc', ends[i]; yield 'line', (ends[i][2], ends[(i + 1) % n][0])

pt = lambda p: f'{p[0] + OX:.4f} {p[1] + OY:.4f}'
def line(a, b, layer, w=.15): out.append(f'(gr_line (start {pt(a)}) (end {pt(b)}) (stroke (width {w}) (type default)) (layer "{layer}") (tstamp {uid(layer, a, b)}))')
def rect(a, b, layer, w=.15): out.append(f'(gr_rect (start {pt(a)}) (end {pt(b)}) (stroke (width {w}) (type dash)) (fill none) (layer "{layer}") (tstamp {uid(layer, a, b)}))')
def text(t, x, y, layer='Cmts.User', size=1.5, just=''):
    t = t.replace('\n', '\\n')
    out.append(f'(gr_text "{t}" (at {pt((x, y))}) (layer "{layer}") (tstamp {uid("t", t, x, y)}) (effects (font (size {size} {size}) (thickness {size * .13:.3f})){just}))')
def dim(a, b, h, vertical=False):
    v = abs(b[1] - a[1]) if vertical else abs(b[0] - a[0]); m = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
    tx = (a[0] + h - 1.6, m[1]) if vertical else (m[0], a[1] + h - 1.6)
    out.append(f'(dimension (type orthogonal) (layer "Cmts.User") (tstamp {uid("d", a, b, h)}) (pts (xy {pt(a)}) (xy {pt(b)})) (height {h}) (orientation {int(vertical)})'
               f'(gr_text "{v:.2f}" (at {pt(tx)}{" 90" if vertical else ""}) (layer "Cmts.User") (tstamp {uid("dt", a, b, h)}) (effects (font (size 1.5 1.5) (thickness 0.2))))'
               '(format (prefix "") (suffix "") (units 3) (units_format 0) (precision 2)) (style (thickness 0.12) (arrow_length 1) (text_position_mode 0) (extension_height 0.5) (extension_offset 0.5) keep_text_aligned))')

def circuit():
    """reference -> (path, footprint, value) from the schematic, so that KiCad knows these are the same parts"""
    r = {}
    for f in ('power', 'modules', 'hdmi', 'usb-hub', 'usb-ports'):
        for s in re.split(r'\n(?=\(symbol \(lib_id)', open(f'{HERE}/{f}.kicad_sch').read())[1:]:
            g = lambda k: re.search(k, s)
            r[g(r'"Reference" "([^"]*)"')[1]] = ('/' + g(r'\(path "/[^/]*/([^"]*)"')[1] + '/' + g(r'\(uuid ([^)]*)\)')[1], g(r'"Footprint" "([^"]*)"')[1], g(r'"Value" "([^"]*)"')[1])
    return r
PARTS = circuit()
def wiring():
    """(reference, pin) -> net, as KiCad itself reads the schematic"""
    f = os.path.join(tempfile.mkdtemp(), 'net')
    subprocess.run(['kicad-cli', 'sch', 'export', 'netlist', '-o', f, f'{HERE}/tang-board.kicad_sch'], check=True, capture_output=True)
    t = open(f).read(); t = t[t.index('(nets'):]
    return {(r, p): b[1] for b in re.finditer(r'\(net \(code "\d+"\) \(name "([^"]*)"\)(.*?)(?=\n    \(net |\Z)', t, re.S) for r, p in re.findall(r'\(ref "([^"]*)"\) \(pin "([^"]*)"\)', b[2])}
WIRES = wiring(); NETS = {n: i + 1 for i, n in enumerate(sorted(set(WIRES.values())))}
def items(t, head):
    """the parts of t that start with head, with their brackets"""
    i = 0
    while (i := t.find(head, i)) >= 0:
        d = q = 0
        for j in range(i, len(t)):
            if t[j] == '"': q ^= 1
            if not q: d += (t[j] == '(') - (t[j] == ')')
            if d == 0: break
        yield t[i:j + 1]; i = j
done = set()
def place(ref, x, y, rot=0, fp=None, value='', drill=None):
    path, f, v = PARTS.get(ref, ('', fp, value)); lib, name = f.split(':')
    t = open(f'{HERE if lib == "own" else FP}/{lib}.pretty/{name}.kicad_mod').read(); done.add(ref)
    # some library files write names without quotes
    t = re.sub(r'\((footprint|layer|pad|fp_text \w+|model) ([^"\s()]+)(?=[\s)])', r'(\1 "\2"', t); t = re.sub(r'\(fp_text (reference|value|user) ([^"\s()]+)(?=\s)', r'(fp_text \1 "\2"', t)
    t = re.sub(r'\(tstamp [^)]*\)', lambda m, c=iter(range(9999)): f'(tstamp {uid(ref, next(c))})', t); t = re.sub(r'\s*\(tedit [^)]*\)', '', t)
    t = re.sub(r'^\(footprint "[^"]*"\s*(\(version \d+\))?\s*(\(generator [^)]*\))?\s*\(layer "F.Cu"\)', '', t.strip())
    t = t.replace('"REF**"', f'"{ref}"', 1).replace(f'fp_text value "{name}"', f'fp_text value "{v}"', 1)
    if drill:                               # the hole's size, and room for the original's 4 mm screw head or the pin
        t = re.sub(r'\(size [\d.]+ [\d.]+\) \(drill [\d.]+\)', f'(size {drill} {drill}) (drill {drill})', t)
        t = re.sub(r'\(end [\d.]+ 0\)(?=[^\n]*(CrtYd|Cmts))', '(end 2.35 0)' if 'screw' in value else '(end 1.65 0)', t)
    if ref[0] == 'H': t = t.replace('(attr ', '(attr board_only ', 1)
    if ref[0] != 'M': t = re.sub(r'(\(fp_text reference "[^"]*" \([^)]*\)) \(layer "F.SilkS"\)', r'\1 (layer "F.Fab") hide', t)   # no room to print them
    if ref[0] not in 'JMS': t = re.sub(r'(\(fp_text value "[^"]*" \([^)]*\) \(layer "F.Fab"\))(?! hide)', r'\1 hide', t)
    def pad(p):
        n = re.match(r'\(pad "?([^"\s]*)', p)[1]; net = WIRES.get((ref, n))
        if rot: p = re.sub(r'\(at ([-\d.]+) ([-\d.]+)(?: ([-\d.]+))?\)', lambda m: f'(at {m[1]} {m[2]} {(float(m[3] or 0) + rot) % 360:g})', p, count=1)
        return p[:-1] + f' (net {NETS[net]} "{net}"))' if net else p
    for p in list(items(t, '(pad ')): t = t.replace(p, pad(p), 1)
    def zone(m):                            # in a board, zones of a footprint are in the board's coordinates
        u, v, r = float(m[1]), float(m[2]), math.radians(rot)
        return f'(xy {OX + x + u * math.cos(r) + v * math.sin(r):.4f} {OY + y - u * math.sin(r) + v * math.cos(r):.4f})'
    for z in list(items(t, '(zone ')): t = t.replace(z, re.sub(r'\(xy ([-\d.]+) ([-\d.]+)\)', zone, z), 1)
    if rot: t = re.sub(r'(\(fp_text \w+ "[^"]*" \(at [-\d.]+ [-\d.]+)(?: ([-\d.]+))?\)', lambda m: f'{m[1]} {(float(m[2] or 0) + rot) % 180:g})', t)
    out.append(f'(footprint "{f}" (layer "F.Cu") (tstamp {uid("fp", ref)}) (at {pt((x, y))} {rot})' + (f' (path "{path}")' if path else '') + t)

def board():
    for k, p in edges():
        if k == 'line': line(*p, 'Edge.Cuts', .1)
        else: out.append(f'(gr_arc (start {pt(p[0])}) (mid {pt(p[1])}) (end {pt(p[2])}) (stroke (width 0.1) (type default)) (layer "Edge.Cuts") (tstamp {uid("arc", p[1])}))')
    for i, (x, d) in enumerate(SCREWS): place(f'H{i + 1}', x, Y(d), fp='MountingHole:MountingHole_2.7mm_M2.5', value='case screw', drill=SCREW_HOLE)
    for i, (x, d) in enumerate(PINS): place(f'H{i + 6}', x, Y(d), fp='MountingHole:MountingHole_2.5mm', value='case pin', drill=PIN_HOLE)
    # each port so that its front is FACE outside the edge; the numbers are the footprints' own
    place('SW1', BUTTON + 2.25, Y(RECESS_D) - 2.8, 180)
    place('J1', USBC, DEPTH_L + FACE - 3.675)
    place('J7', HDMI, DEPTH_L + FACE - 4.5)
    for i, x in enumerate(USB): place(f'J{9 + i}', x - 3.5, DEPTH_L + FACE - 12.99)
    place('J13', USB_IN + 3.5, Y(DEPTH_R) + 13.0, 180)
    place('M1', *TANG, 90)
    place('M2', *PICO, 270)
    place('J14', WIDTH - 4.3, Y(KEYBOARD_D), 90)        # contact 1, 5 V, towards the back
    place('J5', LIGHTS, 3.3, 180)
    place('J3', 83.81, 25.0, 270)                       # contact 4, GND, at the left
    place('J15', 66.0, 23.6, 90); place('J16', 66.0, 28.0, 90)      # jumpers for the lights
    place('J6', LEFT - 1.7, 11.8, 90)                   # the plug lies in front of the right part of the board
    for ref, x, y, rot in re.findall(r'([A-Z]+\d+) ([\d.]+) ([\d.]+) (\d+)', SMALL): place(ref, float(x), float(y), int(rot))
    missing = set(PARTS) - done; missing = {m for m in missing if m[0] != '#'}
    assert not missing, missing
    for s, x, y in (('TANG NANO 20K', 38, 39.2), ('PICO', 28, 17.15), ('GND', 76.19, 27.6), ('D+', 78.73, 27.6), ('D-', 81.27, 27.6), ('USB FROM PICO', 80, 29.4), ('LIGHTS', 68.5, 25.8), ('HDMI IN', 70.5, 21.1), ('3V3', 62.9, 23.6), ('5V', 73.9, 23.6), ('INVERT', 67.3, 30.2), ('FAN 5V GND', 110.3, 23.3), ('5V', 117, 22.4), ('3V3', 120, 22.4), ('GND', 123, 22.4)): text(s, x, y, 'F.SilkS', .8)
    b = DEPTH_L
    for i, x in enumerate([BUTTON, USBC, HDMI] + USB): dim((0, b), (x, b), 6 + 3.5 * i)
    dim((0, b), (WIDTH, b), 30.5); dim((0, 0), (LEFT, 0), -5); dim((0, 0), (0, b), -5, True); dim((WIDTH, Y(DEPTH_R)), (WIDTH, b), 6, True)
    text('DRAFT: not tried, not reviewed. Not for ordering.\nSizes measured in photos.\nBack of the case is at the bottom.', LEFT + 5, 5, 'Cmts.User', 2, ' (justify left)')
    if os.path.exists(f'{HERE}/tracks.txt'): out.append(re.sub(r'\(net @([^@]*)@\)', lambda m: f'(net {NETS[m[1]]})', re.sub(r'\(net @([^@]*)@\) \(net_name @@\)', lambda m: f'(net {NETS[m[1]]}) (net_name "{m[1]}")', open(f'{HERE}/tracks.txt').read())))
    names = [(0, 'F.Cu', 'signal'), (1, 'In1.Cu', 'power'), (2, 'In2.Cu', 'power'), (31, 'B.Cu', 'signal'), (32, 'B.Adhes', 'user'), (33, 'F.Adhes', 'user'), (34, 'B.Paste', 'user'), (35, 'F.Paste', 'user'), (36, 'B.SilkS', 'user'), (37, 'F.SilkS', 'user'), (38, 'B.Mask', 'user'), (39, 'F.Mask', 'user'),
             (40, 'Dwgs.User', 'user'), (41, 'Cmts.User', 'user'), (44, 'Edge.Cuts', 'user'), (45, 'Margin', 'user'), (46, 'B.CrtYd', 'user'), (47, 'F.CrtYd', 'user'), (48, 'B.Fab', 'user'), (49, 'F.Fab', 'user')]
    layers = '\n'.join(f'({n} "{l}" {t})' for n, l, t in names)
    open(f'{HERE}/tang-board.kicad_pcb', 'w').write('(kicad_pcb (version 20221018) (generator pcbnew)\n(general (thickness 1.6))\n(paper "A4")\n(title_block (title "Board") (date "2026-12-22") (rev "draft 1") (company "Tang Nano 20K board for the THEA1200 case"))\n'
        f'(layers\n{layers}\n)\n(setup (pad_to_mask_clearance 0) (aux_axis_origin {OX} {OY}) (grid_origin {OX} {OY}))\n(net 0 "")\n' + ''.join(f'(net {i} "{n}")\n' for n, i in NETS.items()) + '\n'.join(out) + '\n)\n')

def template():
    """A4, real size: a strip for the back of the case, and the board"""
    o = []; t = lambda s, x, y, a='': o.append(f'<text x="{x:.2f}" y="{y:.2f}" {a}>{s}</text>'); L = 20
    t('THEA1200 board for the Tang Nano 20K, real size', L, 14, 'font-size="5.5" font-weight="bold"'); t('For a paper test only.', L, 21)
    o.append('<path d="M20 28H120M20 25.5V30.5M120 25.5V30.5M70 26.5V29.5" stroke="#000" stroke-width=".3" fill="none"/>'); t('Print at 100 % on A4, landscape. This line must be 100 mm long.', 123, 29.3)
    t('1. Strip for the back of the case', L, 42, 'font-weight="bold"'); t('Cut along the dashed line and hold it under the openings: does each mark meet the middle of its opening?', L, 47)
    o.append(f'<rect x="{L}" y="52" width="{WIDTH}" height="20" fill="none" stroke="#000" stroke-width=".25" stroke-dasharray="2 1"/>')
    ports = [(BUTTON, 'ON/OFF', 6), (USBC, 'POWER IN', 9), (HDMI, 'TV', 15)] + [(x, f'USB {i + 1}', 13.1) for i, x in enumerate(USB)]
    for x, n, w in ports: o.append(f'<path d="M{L + x:.2f} 52V57" stroke="#c00" stroke-width=".3"/><rect x="{L + x - w / 2:.2f}" y="57" width="{w}" height="5" fill="#dde3ea" stroke="#000" stroke-width=".25"/>'); t(n, L + x, 69, 'text-anchor="middle"')
    t('2. The board, seen from above', L, 85, 'font-weight="bold"'); t('Only for when the case is open anyway: lay it on the board and compare screws, pins and ports.', L, 90)
    T = 95; o.append('<polygon points="%s" fill="none" stroke="#000" stroke-width=".3"/>' % ' '.join(f'{L + x:.2f},{T + y:.2f}' for x, y, _ in outline()))
    for n, (x, y), w, h in (('Tang Nano 20K', TANG, 54.04, 22.55), ('Raspberry Pi Pico', PICO, 51, 21)): o.append(f'<rect x="{L + x - w / 2:.2f}" y="{T + y - h / 2:.2f}" width="{w}" height="{h}" fill="none" stroke="#36c" stroke-width=".25" stroke-dasharray="1.5 1"/>'); t(n, L + x, T + y, 'text-anchor="middle" fill="#36c"')
    for l, h in ((SCREWS, SCREW_HOLE), (PINS, PIN_HOLE)):
        for x, d in l: o.append(f'<circle cx="{L + x:.2f}" cy="{T + Y(d):.2f}" r="{h / 2}" fill="none" stroke="#c00" stroke-width=".25"/>')
    for x, n, w in ports: y = T + Y(RECESS_D if x < RECESS else 0); o.append(f'<path d="M{L + x:.2f} {y:.2f}v-5" stroke="#c00" stroke-width=".3"/>'); t(n, L + x, T + DEPTH_L + 5, 'text-anchor="middle"')
    t('Measured in photos, using the original parts as rulers. Not for ordering a board.', L, T + DEPTH_L + 14)
    open(f'{HERE}/../../docs/images/tang-board-template.svg', 'w').write('<svg xmlns="http://www.w3.org/2000/svg" width="297mm" height="210mm" viewBox="0 0 297 210" font-family="sans-serif" font-size="3.6">\n<rect width="297" height="210" fill="#fff"/>\n' + '\n'.join(o) + '</svg>\n')

board(); template(); print('ON/OFF to USB 4: %.1f, POWER IN to USB 4: %.1f' % (USB[3] - BUTTON, USB[3] - USBC))
